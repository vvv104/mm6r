#include "mm6r/app/creation_screen.h"

#include "mm6r/assets/indoor_sprites.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <utility>

namespace mm6r::app {

namespace {

constexpr Vec2 kFrame{640.0f, 480.0f};
// GLOBAL.TXT (read from the exe): "CREATE PARTY", what OK says too early,
// and with more points spent than there are.
constexpr std::size_t kTitleText = 51;
constexpr std::size_t kNotReadyText = 412;
constexpr std::size_t kTooManyText = 413;
constexpr double kMessageSeconds = 4.0; // read from the exe
// The exe moves its pictures a step with each frame it draws, as fast as it
// can; these are a machine's of its time, whatever the frame rate.
constexpr double kFramesASecond = 30.0;
constexpr double kPressedSeconds = 0.1;
constexpr std::size_t kCharacters = 4;

// The numbers after `prefix` in `command`, separated by dots.
std::optional<std::vector<std::size_t>> numbersAfter(std::string_view command, std::string_view prefix) {
    if (!command.starts_with(prefix)) {
        return std::nullopt;
    }
    std::vector<std::size_t> out;
    auto rest = command.substr(prefix.size());
    while (!rest.empty()) {
        std::size_t value = 0;
        const auto [end, error] = std::from_chars(rest.data(), rest.data() + rest.size(), value);
        if (error != std::errc()) {
            return std::nullopt;
        }
        out.push_back(value);
        rest = rest.substr(static_cast<std::size_t>(end - rest.data()));
        if (rest.starts_with('.')) {
            rest = rest.substr(1);
        }
    }
    return out;
}

std::vector<std::string> defaultNames(const rules::PartyCreationRules& creation,
                                      const data::NumberedText& global) {
    std::vector<std::string> names;
    names.reserve(creation.party.size());
    for (const auto& c : creation.party) {
        names.emplace_back(global.at(static_cast<std::size_t>(c.nameText)));
    }
    return names;
}

} // namespace

CreationScreen::CreationScreen(const assets::AssetCatalog& catalog, const data::Font& font,
                               const data::Font& title, ui::Node layout, const rules::CharacterRules& rules,
                               const rules::PartyCreationRules& creation, const data::NumberedText& global,
                               std::vector<std::string> classNames)
    : m_catalog(&catalog), m_font(assets::FontAtlas::build(font)),
      m_fontTexture(m_font.image(), render::Texture::Filter::Point),
      m_titleFont(assets::FontAtlas::build(title)),
      m_titleTexture(m_titleFont.image(), render::Texture::Filter::Point), m_layout(std::move(layout)),
      m_painter(catalog, m_font, m_fontTexture), m_rules(&rules), m_creation(creation), m_global(&global),
      m_classNames(std::move(classNames)), m_party(rules, creation, defaultNames(creation, global)) {}

core::Result<std::unique_ptr<CreationScreen>>
CreationScreen::open(const assets::AssetCatalog& catalog, const std::filesystem::path& layout,
                     const rules::CharacterRules& rules, const rules::PartyCreationRules& creation,
                     const data::NumberedText& global, std::vector<std::string> classNames) {
    const auto font = catalog.font("create.fnt");
    if (!font) {
        return font.error();
    }
    const auto title = catalog.font("cchar.fnt");
    if (!title) {
        return title.error();
    }
    std::ifstream in(layout, std::ios::binary);
    if (!in) {
        return core::makeError("cannot open", layout.generic_string());
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto node = ui::parseLayout(text, layout.generic_string());
    if (!node) {
        return node.error();
    }
    return std::unique_ptr<CreationScreen>(new CreationScreen(catalog, font.value(), title.value(),
                                                              std::move(node).value(), rules, creation,
                                                              global, std::move(classNames)));
}

void CreationScreen::draw(render::Canvas& canvas, IVec2 viewport) {
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrame.y;
    const Vec2 size = kFrame * scale;
    const Vec2 position((screen.x - size.x) / 2.0f, 0.0f);
    canvas.fill({0.0f, 0.0f}, screen, 0x000000FF);
    ui::CreationMotion motion{.frame = static_cast<std::size_t>(m_seconds * kFramesASecond),
                              .selection = {},
                              .pressed = m_seconds < m_pressedUntil ? m_pressed : std::string()};
    if (const auto group = m_catalog->frames().findGroup("aframe1")) {
        motion.selection = assets::spriteImage(m_catalog->frames(), *group, m_seconds, 0).sprite;
    }
    auto bindings =
        ui::creationBindings(m_party, *m_rules, m_creation, *m_global, m_classNames, m_selection, motion);
    if (m_typing) {
        // The name being typed, its caret in the second half of each second (the exe's).
        const bool caret = m_seconds - std::floor(m_seconds) > 0.5;
        bindings = [inner = std::move(bindings), path = std::format("creation.{}.name", *m_typing),
                    shown = m_typed + (caret ? "_" : "")](std::string_view asked) {
            return asked == path ? std::optional<std::string>(shown) : inner(asked);
        };
    }
    m_placed = ui::arrange(m_layout, position, size, scale, bindings);
    m_painter.draw(canvas, m_placed, scale, m_strings, bindings);
    // The title, over the sky.
    const auto title = m_global->at(kTitleText);
    const float width = m_titleFont.width(title, 1.0f);
    const float x = std::floor((kFrame.x - width) / 2.0f) + 1.0f;
    std::vector<render::Canvas::Quad> quads;
    for (const auto& g : m_titleFont.layout(title, position + Vec2(x * scale, 0.0f), scale)) {
        quads.push_back({.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
    }
    canvas.draw(m_titleTexture, quads);
    // The sky goes past the sides of the frame.
    if (position.x > 0.0f) {
        canvas.fill({0.0f, 0.0f}, {position.x, screen.y}, 0x000000FF);
        canvas.fill({position.x + size.x, 0.0f}, {screen.x - position.x - size.x, screen.y}, 0x000000FF);
    }
}

void CreationScreen::update(float seconds) {
    m_seconds += static_cast<double>(seconds);
}

std::string_view CreationScreen::message() const noexcept {
    return m_seconds < m_messageUntil ? m_global->at(m_tooMany ? kTooManyText : kNotReadyText)
                                      : std::string_view();
}

void CreationScreen::press(std::string_view button) {
    m_pressed = button;
    m_pressedUntil = m_seconds + kPressedSeconds;
}

void CreationScreen::endTyping(bool keep) {
    if (m_typing && keep && m_typed.find_first_not_of(' ') != std::string::npos) {
        m_party.setName(*m_typing, m_typed);
    }
    m_typing.reset();
    m_typed.clear();
}

void CreationScreen::type(std::string_view text) {
    if (!m_typing) {
        return;
    }
    constexpr std::size_t kLongest = 15;
    auto& name = m_typed;
    // UTF-8 to the font's Windows-1252: the letters up to 255.
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        unsigned code = lead;
        std::size_t length = 1;
        if (lead >= 0xC0 && lead < 0xE0 && i + 1 < text.size()) {
            code = ((lead & 0x1FU) << 6U) | (static_cast<unsigned char>(text[i + 1]) & 0x3FU);
            length = 2;
        } else if (lead >= 0xE0) {
            code = 0x100; // beyond the font
            length = lead >= 0xF0 ? 4 : 3;
        }
        if (code >= 0x20 && code < 0x100 && code != 0x7F && name.size() < kLongest) {
            name += static_cast<char>(code);
        }
        i += length;
    }
}

void CreationScreen::key(platform::Key key) {
    using platform::Key;
    if (m_typing) {
        if (key == Key::Backspace) {
            if (!m_typed.empty()) {
                m_typed.pop_back();
            }
        } else if (key == Key::Enter || key == Key::Escape) {
            endTyping(key == Key::Enter);
        }
        return;
    }
    // The statistics one after another, those of a character after another's.
    constexpr auto kStats = rules::kStatistics;
    constexpr auto kAll = kStats * kCharacters;
    auto at = (m_selection.character * kStats) + m_selection.statistic;
    switch (key) {
    case Key::Left:
        at = at >= kStats ? at - kStats : at;
        break;
    case Key::Right:
        at = at + kStats < kAll ? at + kStats : at;
        break;
    case Key::Up:
        at = (at + kAll - 1) % kAll;
        break;
    case Key::Down:
        at = (at + 1) % kAll;
        break;
    case Key::Digit1:
    case Key::Digit2:
    case Key::Digit3:
    case Key::Digit4:
        at = ((static_cast<std::size_t>(key) - static_cast<std::size_t>(Key::Digit1)) * kStats) +
             m_selection.statistic;
        break;
    case Key::Equals:
    case Key::KeypadPlus:
        command("creation.raise");
        return;
    case Key::Minus:
    case Key::KeypadMinus:
        command("creation.lower");
        return;
    case Key::Enter:
        command("creation.ok");
        return;
    default:
        return;
    }
    m_selection = {.character = at / kStats, .statistic = at % kStats};
}

void CreationScreen::click(Vec2 point) {
    if (const auto* button = ui::buttonAt(m_placed, point)) {
        command(button->node->command);
    }
}

std::string CreationScreen::inspected(Vec2 point) const {
    const auto* button = ui::buttonAt(m_placed, point);
    if (button == nullptr) {
        return {};
    }
    const std::string_view command = button->node->command;
    if (const auto select = numbersAfter(command, "creation.select."); select && select->size() == 2) {
        return std::format("stat.{}", (*select)[1]);
    }
    if (const auto line = numbersAfter(command, "creation.class."); line && line->size() == 1) {
        return std::format("class.{}", (*line)[0]);
    }
    if (const auto offer = numbersAfter(command, "creation.pick."); offer && offer->size() == 1) {
        const auto offered = m_party.offeredSkills(m_selection.character);
        return (*offer)[0] < offered.size() ? std::format("skill.{}", offered[(*offer)[0]]) : std::string();
    }
    if (const auto slot = numbersAfter(command, "creation.skill.");
        slot && slot->size() == 2 && (*slot)[0] < m_party.characters().size()) {
        auto skills = m_party.startSkills((*slot)[0]);
        for (const auto pick : m_party.characters()[(*slot)[0]].picks) {
            if (pick >= 0) {
                skills.push_back(static_cast<std::size_t>(pick));
            }
        }
        return (*slot)[1] < skills.size() ? std::format("skill.{}.masteries", skills[(*slot)[1]])
                                          : std::string();
    }
    return {};
}

void CreationScreen::command(std::string_view command) {
    const auto statistic = static_cast<rules::Statistic>(m_selection.statistic);
    // The clicks' sounds (read from the exe), named in rules::SoundRules.
    const auto selectCharacter = [this](std::size_t character) {
        if (character != m_selection.character) {
            m_sounds.emplace_back("selectCharacter");
        }
        m_selection.character = character;
    };
    if (command == "creation.raise") {
        m_party.raise(m_selection.character, statistic);
        press("raise");
        m_sounds.emplace_back("plus");
    } else if (command == "creation.lower") {
        m_party.lower(m_selection.character, statistic);
        press("lower");
        m_sounds.emplace_back("minus");
    } else if (command == "creation.ok") {
        endTyping(true);
        press("ok");
        m_done = m_party.ready();
        if (!m_done) {
            m_messageUntil = m_seconds + kMessageSeconds;
            m_tooMany = m_party.pool() < 0;
        }
    } else if (const auto name = numbersAfter(command, "creation.name."); name && name->size() == 1) {
        if ((*name)[0] < m_party.characters().size()) {
            m_typing = (*name)[0];
            m_typed.clear();
        }
    } else if (const auto who = numbersAfter(command, "creation.character."); who && who->size() == 1) {
        selectCharacter(std::min((*who)[0], kCharacters - 1));
    } else if (const auto select = numbersAfter(command, "creation.select."); select && select->size() == 2) {
        selectCharacter((*select)[0]);
        m_selection.statistic = (*select)[1];
    } else if (const auto line = numbersAfter(command, "creation.class."); line && line->size() == 1) {
        m_party.setClass(m_selection.character, (*line)[0]);
        m_sounds.emplace_back("selectCharacter");
    } else if (const auto offer = numbersAfter(command, "creation.pick."); offer && offer->size() == 1) {
        const auto offered = m_party.offeredSkills(m_selection.character);
        if ((*offer)[0] < offered.size()) {
            m_party.pick(m_selection.character, offered[(*offer)[0]]);
            m_sounds.emplace_back("skill");
        }
    } else if (const auto slot = numbersAfter(command, "creation.skill."); slot && slot->size() == 2) {
        // A pick is let go, its character selected; the class's own are kept.
        const auto own = (*slot)[0] < kCharacters ? m_party.startSkills((*slot)[0]).size() : 0;
        if ((*slot)[0] < kCharacters && (*slot)[1] >= own) {
            m_selection.character = (*slot)[0];
            m_party.unpick((*slot)[0], (*slot)[1] - own);
            m_sounds.emplace_back("skill");
        }
    } else if (const auto faces = static_cast<int>(m_creation.faces.size()); faces > 0) {
        for (const auto& [prefix, step] :
             {std::pair{"creation.facePrev.", faces - 1}, std::pair{"creation.faceNext.", 1}}) {
            if (const auto which = numbersAfter(command, prefix); which && which->size() == 1) {
                const auto c = (*which)[0];
                if (c < m_party.characters().size()) {
                    m_party.setFace(c, (m_party.characters()[c].face + step) % faces, m_names);
                    m_selection.character = c;
                    m_turned.emplace_back(c, m_party.characters()[c].face);
                }
            }
        }
    }
}

} // namespace mm6r::app
