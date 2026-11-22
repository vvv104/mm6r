#include "mm6r/app/in_game.h"

#include "mm6r/assets/outdoor_mesh.h"
#include "mm6r/data/route.h"
#include "mm6r/render/renderer.h"

#include <algorithm>
#include <array>
#include <format>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

// How long a text an event showed stays on the screen, seconds.
constexpr float kMessageSeconds = 4.0f;
// How long what people say in a house stays there.
constexpr float kTalkSeconds = 60.0f;

// The font of the interface's texts (icons.lod).
constexpr std::string_view kFont = "arrus.fnt";
// GLOBAL.TXT: a proprietor and their title ("%s the %s").
constexpr std::size_t kOwnerText = 429;

// GLOBAL.TXT: how the game names leaving a house; the weekdays from Sunday,
// the months, the halves of the day.
constexpr std::size_t kExitBuildingText = 80;
// GLOBAL.TXT: a journey ("%d days to %s"), and a stable or boat with none today.
constexpr std::size_t kJourneyText = 404;
constexpr std::size_t kNoJourneyText = 561;
constexpr std::array<std::size_t, 7> kWeekdayText{222, 145, 230, 243, 227, 91, 188};
constexpr std::size_t kFirstMonthText = 415;
constexpr std::size_t kAmText = 472;
constexpr std::size_t kPmText = 473;

// `pattern` (a string of GLOBAL.TXT) with its %d and %s filled with `values`
// in order.
std::string filled(std::string_view pattern, std::initializer_list<std::string_view> values) {
    std::string out;
    const auto* value = values.begin();
    for (std::size_t at = 0; at < pattern.size(); ++at) {
        if (pattern[at] == '%' && at + 1 < pattern.size() &&
            (pattern[at + 1] == 'd' || pattern[at + 1] == 's') && value != values.end()) {
            out += *value++;
            ++at;
        } else {
            out += pattern[at];
        }
    }
    return out;
}

// "9:46pm Tuesday 2 January 1165", as the original shows the time.
std::string timeText(const game::GameClock::Date& date, const data::NumberedText& text) {
    const int hour = date.hour % 12 == 0 ? 12 : date.hour % 12;
    return std::format("{}:{:02}{} {} {} {} {}", hour, date.minute,
                       text.at(date.hour < 12 ? kAmText : kPmText),
                       text.at(kWeekdayText.at(static_cast<std::size_t>(date.weekday))), date.day,
                       text.at(kFirstMonthText + static_cast<std::size_t>(date.month)), date.year);
}

} // namespace

InGame::InGame(const assets::AssetCatalog& catalog, const game::MapSource& maps,
               const rules::Movement& movement, const rules::Travel& travel, const rules::Clock& clock)
    : m_catalog(&catalog), m_maps(&maps), m_world(maps, travel, clock), m_movement(movement) {}

core::Result<std::unique_ptr<InGame>>
InGame::start(const assets::AssetCatalog& catalog, const game::MapSource& maps,
              const rules::Movement& movement, const rules::Travel& travel, const rules::Clock& clock,
              const rules::NewGame& newGame, rules::Arrivals arrivals, rules::HouseVideos houseVideos) {
    std::unique_ptr<InGame> game(new InGame(catalog, maps, movement, travel, clock));
    game->m_arrivals = std::move(arrivals);
    game->m_houseVideos = std::move(houseVideos);
    auto canvas = render::Canvas::create();
    if (!canvas) {
        return canvas.error();
    }
    game->m_canvas = std::move(canvas).value();
    const auto font = catalog.font(kFont);
    if (!font) {
        return font.error();
    }
    game->m_font = assets::FontAtlas::build(font.value());
    game->m_fontTexture = render::Texture(game->m_font->image(), render::Texture::Filter::Linear);
    game->m_world.clock().setTime(0, newGame.hour);
    if (auto entered = game->m_world.enterAtStart(newGame.map); !entered) {
        return entered.error();
    }
    if (auto shown = game->showMap(); !shown) {
        return shown.error();
    }
    return game;
}

core::Result<void> InGame::showMap() {
    auto view = m_world.outdoor() != nullptr ? render::MapView::createOutdoor(*m_catalog, *m_world.outdoor())
                                             : render::MapView::createIndoor(*m_catalog, *m_world.indoor());
    if (!view) {
        return view.error();
    }
    m_view = std::move(view).value();
    m_mapSeconds = 0.0;
    m_shownLoads = m_world.mapLoads();
    m_message.clear();
    m_messageSeconds = 0.0f;
    m_previous = m_world.party();
    placeCamera();
    return {};
}

bool InGame::offersJourneys() const {
    const auto* house = m_world.house();
    return house != nullptr && !data::routes(*house).empty();
}

std::vector<InGame::Choice> InGame::choices() const {
    std::vector<Choice> list;
    const auto* house = m_world.house();
    if (house == nullptr) {
        return list;
    }
    const int today = m_world.clock().date().weekday;
    for (const auto& route : data::routes(*house)) {
        const auto* map = data::routeMap(route, m_catalog->mapStats());
        if (map != nullptr && route.runsOn(today)) {
            const auto days = std::to_string(route.days);
            list.push_back({.label = filled(m_maps->text().at(kJourneyText), {days, map->name}),
                            .map = map,
                            .days = route.days});
        }
    }
    for (const auto* npc : m_world.people()) {
        for (const auto event : npc->events) {
            if (event != 0) {
                list.push_back(
                    {.label = std::format("{}: {}", npc->name, m_world.topic(event)), .event = event});
            }
        }
    }
    return list;
}

bool InGame::handleEvent(const platform::Event& event) {
    if (m_world.house() == nullptr || event.type != platform::Event::Type::KeyDown) {
        m_controls.handle(event);
        return false;
    }
    // In a house the keys pick a journey or topic and leave; the party does not walk.
    const auto list = choices();
    switch (event.key) {
    case platform::Key::Escape:
        m_world.leaveHouse();
        m_choice = 0;
        break;
    case platform::Key::Up:
        m_choice = m_choice == 0 ? 0 : m_choice - 1;
        break;
    case platform::Key::Down:
        m_choice = list.empty() ? 0 : std::min(m_choice + 1, list.size() - 1);
        break;
    case platform::Key::Enter:
    case platform::Key::Space:
        if (m_choice < list.size() && list[m_choice].map != nullptr) {
            m_journey = list[m_choice];
        } else if (m_choice < list.size()) {
            m_world.talk(list[m_choice].event);
        }
        break;
    default:
        break;
    }
    return true;
}

core::Result<void> InGame::update(float seconds) {
    m_mapSeconds += static_cast<double>(seconds);
    // The mouse turns the party at once and tilts the view.
    const Vec2 look = m_controls.takeLook();
    game::Placement turned = m_world.party();
    turned.yaw += look.x;
    m_world.placeParty(turned);
    m_previous.yaw += look.x;
    m_camera.turn(0.0f, look.y);
    // A journey picked in a stable or boat: the days pass and the party
    // arrives on another map.
    if (m_journey) {
        const auto journey = *std::exchange(m_journey, std::nullopt);
        std::optional<game::Placement> arrival;
        if (const auto* house = m_world.house(); house != nullptr) {
            if (const auto* at = m_arrivals.find(house->number, journey.map->file); at != nullptr) {
                arrival = game::Placement{.position = at->position, .yaw = at->yaw};
            }
        }
        if (auto travelled = m_world.travel(journey.map->file, journey.days, arrival); !travelled) {
            return travelled.error();
        }
        m_choice = 0;
    }
    // In a house the party stands where it entered: no acting, no walking.
    const bool inside = m_world.house() != nullptr;
    if (const auto* house = m_world.house(); house == nullptr) {
        m_houseScreen.reset();
        m_screenHouse = 0;
    } else if (!m_houseScreen || m_screenHouse != house->number) {
        // The portrait of the first of the people in it (NPCdata.txt); where
        // the proprietor's comes from is not known yet (open-questions.md).
        const auto people = m_world.people();
        const auto portrait =
            people.empty() ? std::string{} : std::format("NPC{:03}", people.front()->picture);
        m_houseScreen = HouseScreen::open(*m_catalog, m_houseVideos.of(house->picture), portrait);
        m_screenHouse = house->number;
    }
    if (m_houseScreen) {
        if (auto played = m_houseScreen->update(seconds); !played) {
            return played.error();
        }
    }
    if (m_controls.takeAct() && !inside) {
        m_world.act(m_camera.position, m_camera.forward(), m_movement.reach);
    }
    // A journey or an event took the party into another map.
    if (m_world.mapLoads() != m_shownLoads) {
        if (auto shown = showMap(); !shown) {
            return shown.error();
        }
    }

    const int steps = m_clock.advance(static_cast<double>(seconds));
    for (int i = 0; i < steps; ++i) {
        m_previous = m_world.party();
        const auto stepped =
            m_world.step(inside ? game::MotionInput{} : m_controls.motion(), m_movement, m_clock.seconds());
        if (!stepped) {
            return stepped.error();
        }
        if (stepped.value().mapChanged || m_world.mapLoads() != m_shownLoads) {
            if (auto shown = showMap(); !shown) {
                return shown.error();
            }
        } else if (stepped.value().doorsMoved && m_world.doors() != nullptr) {
            std::vector<assets::TextureShift> shifts;
            for (const auto& moved : m_world.doors()->textureShifts()) {
                shifts.push_back({.face = moved.face, .shift = moved.shift});
            }
            m_view->moveFaces(m_world.doors()->vertices(), m_world.doors()->movedFaces(), shifts);
        }
    }
    placeCamera();
    // The hint of what the middle of the view is on, and the texts events
    // showed, each for a few seconds.
    m_hint = m_world.hint(m_camera.position, m_camera.forward(), m_movement.reach).value_or(std::string{});
    m_messageSeconds = std::max(0.0f, m_messageSeconds - seconds);
    for (auto& text : m_world.takeMessages()) {
        m_message = std::move(text);
        m_messageSeconds = inside ? kTalkSeconds : kMessageSeconds;
    }
    const std::span<const Vec3> vertices =
        m_world.doors() != nullptr ? m_world.doors()->vertices() : std::span<const Vec3>{};
    m_view->update(m_camera, m_aspect, m_world.clock().hour(), vertices, m_options);
    return {};
}

void InGame::placeCamera() {
    const auto shown = game::interpolate(m_previous, m_world.party(), m_clock.alpha());
    m_camera.position = shown.position + Vec3(0.0f, 0.0f, m_movement.eyeHeight);
    m_camera.yaw = shown.yaw;
}

HouseContent InGame::houseContent(const std::vector<Choice>& list) const {
    const auto* house = m_world.house();
    HouseContent content;
    content.name = house->name;
    if (!house->owner.empty()) {
        content.owner = filled(m_maps->text().at(kOwnerText), {house->owner, house->title});
    }
    if (offersJourneys() && std::ranges::none_of(list, [](const Choice& c) { return c.map != nullptr; })) {
        content.notice = m_maps->text().at(kNoJourneyText);
    }
    for (const auto& choice : list) {
        content.choices.push_back(choice.label);
    }
    content.selected = m_choice;
    if (m_messageSeconds > 0.0f) {
        content.message = m_message;
    }
    content.exit = m_maps->text().at(kExitBuildingText);
    return content;
}

void InGame::draw(IVec2 viewport) {
    if (viewport.x > 0 && viewport.y > 0) {
        m_aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    }
    m_canvas->begin(viewport);
    // A house's screen replaces the view of the world while the party is in it.
    if (m_world.house() != nullptr && m_houseScreen) {
        m_houseScreen->draw(*m_canvas, viewport, *m_font, m_fontTexture, houseContent(choices()));
        return;
    }
    m_view->draw(m_camera, viewport, m_mapSeconds, m_world.clock().hour(), m_options);
    // The minimal HUD: the name of the map as the game's data gives it.
    const auto name = m_catalog->mapStats().nameOf(m_world.mapFile());
    render::Renderer::text({1, 1}, name ? *name : m_world.mapFile());
    render::Renderer::text({1, 2}, timeText(m_world.clock().date(), m_maps->text()));
    if (!m_hint.empty()) {
        render::Renderer::text({1, 3}, m_hint);
    }
    if (m_messageSeconds > 0.0f) {
        render::Renderer::text({1, 5}, m_message);
    }
}

} // namespace mm6r::app
