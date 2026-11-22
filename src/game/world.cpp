#include "mm6r/game/world.h"

#include "mm6r/game/event_vm.h"
#include "mm6r/game/outdoor_grid.h"
#include "mm6r/game/party_motion.h"

#include <algorithm>
#include <utility>

namespace mm6r::game {

using core::Result;

namespace {

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::uint32_t uint32At(const data::EvtStep& step, std::size_t offset) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(step.args[offset + i]) << (8U * i);
    }
    return value;
}

// The states of SetDoorState (assumed from the scripts, open-questions.md).
constexpr std::uint8_t kDoorClose = 0;
constexpr std::uint8_t kDoorOpen = 1;
constexpr std::uint8_t kDoorToggle = 2;

} // namespace

// What the world does for the events of its map. Variables, skills and the
// characters come with the party (M7): until then every test fails and
// changes are dropped.
class WorldEvents final : public EventHost {
public:
    explicit WorldEvents(World& world) : m_world(&world) {}

    void perform(const data::EvtStep& step) override {
        switch (static_cast<data::EvtOp>(step.op)) {
        case data::EvtOp::SetDoorState:
            setDoorState(static_cast<std::uint8_t>(step.args[0]), static_cast<std::uint8_t>(step.args[1]));
            break;
        case data::EvtOp::StatusText:
        case data::EvtOp::ShowMessage:
            show(uint32At(step, 0));
            break;
        default:
            break;
        }
    }
    bool compare(std::uint8_t /*variable*/, std::int32_t /*value*/) override { return false; }
    void change(std::uint8_t /*variable*/, Change /*how*/, std::int32_t /*value*/) override {}
    bool hasSkill(std::uint8_t /*skill*/, std::uint8_t /*mastery*/, std::int32_t /*level*/) override {
        return false;
    }
    void choosePlayer(std::uint8_t /*who*/) override {}
    std::size_t random(std::size_t /*count*/) override { return 0; }

private:
    void setDoorState(std::uint8_t id, std::uint8_t state) {
        if (!m_world->m_doors) {
            return;
        }
        const auto door = m_world->m_doors->doorWithId(id);
        if (!door) {
            return;
        }
        if (state == kDoorClose) {
            m_world->m_doors->close(*door);
        } else if (state == kDoorOpen) {
            m_world->m_doors->open(*door);
        } else if (state == kDoorToggle) {
            m_world->m_doors->toggle(*door);
        }
    }

    void show(std::uint32_t text) {
        const auto& strings = m_world->m_script.strings;
        if (text < strings.size()) {
            m_world->m_messages.push_back(strings[text]);
        }
    }

    World* m_world;
};

Result<void> World::enter(std::string_view file, Placement placement) {
    std::string lower(file);
    std::ranges::transform(lower, lower.begin(), lowerAscii);
    const std::string_view name = std::string_view(lower).substr(0, lower.size() < 4 ? 0 : lower.size() - 4);
    if (!lower.ends_with(".odm") && !lower.ends_with(".blv")) {
        return core::makeError("not a map file (*.odm or *.blv)", std::string(file));
    }
    auto script = m_maps->script(name);
    if (!script) {
        return script.error();
    }
    if (lower.ends_with(".odm")) {
        auto map = m_maps->outdoor(name);
        if (!map) {
            return map.error();
        }
        m_collider =
            Collider::outdoor(map.value().geometry, m_maps->decorations(), map.value().state.monsters);
        m_doors.reset();
        m_map = std::move(map).value();
    } else {
        auto map = m_maps->indoor(name);
        if (!map) {
            return map.error();
        }
        const auto& indoor = map.value();
        m_doors.emplace(indoor.geometry, indoor.state);
        m_collider = Collider::indoor(indoor.geometry, m_doors->vertices(), m_maps->decorations(),
                                      indoor.state.monsters);
        m_map = std::move(map).value();
    }
    m_file = std::move(lower);
    m_body = PartyBody{.placement = placement};
    m_script = std::move(script).value();
    m_messages.clear();
    for (const auto event : m_script.events.events()) {
        const auto steps = m_script.events.event(event);
        if (std::ranges::any_of(steps, [](const data::EvtStep& step) {
                return step.op == static_cast<std::uint8_t>(data::EvtOp::OnLoadMap);
            })) {
            runEvent(event);
        }
    }
    return {};
}

const data::OutdoorMapFiles* World::outdoor() const noexcept {
    return std::get_if<data::OutdoorMapFiles>(&m_map);
}

const data::IndoorMapFiles* World::indoor() const noexcept {
    return std::get_if<data::IndoorMapFiles>(&m_map);
}

std::optional<std::uint16_t> World::eventAlong(Vec3 eye, Vec3 direction, float reach) const {
    const data::IndoorMapFiles* map = indoor();
    if (map == nullptr || !m_doors) {
        return std::nullopt;
    }
    const auto found = faceAlongRay(map->geometry, m_doors->vertices(), eye, direction, reach);
    if (!found) {
        return std::nullopt;
    }
    const auto& face = map->geometry.faces[*found];
    if ((face.attributes & data::BlvFace::kClickable) == 0 || face.extra >= map->geometry.faceExtras.size()) {
        return std::nullopt;
    }
    const auto event = map->geometry.faceExtras[face.extra].event;
    if (event == 0) {
        return std::nullopt;
    }
    return event;
}

bool World::act(Vec3 eye, Vec3 direction, float reach) {
    const auto event = eventAlong(eye, direction, reach);
    if (!event) {
        return false;
    }
    runEvent(*event);
    return true;
}

std::optional<std::string> World::hint(Vec3 eye, Vec3 direction, float reach) const {
    const auto event = eventAlong(eye, direction, reach);
    if (!event) {
        return std::nullopt;
    }
    for (const auto& step : m_script.events.event(*event)) {
        if (step.op == static_cast<std::uint8_t>(data::EvtOp::Hint) && !step.args.empty()) {
            const auto text = static_cast<std::size_t>(step.args[0]);
            if (text < m_script.strings.size() && !m_script.strings[text].empty()) {
                return m_script.strings[text];
            }
        }
    }
    return std::nullopt;
}

void World::runEvent(std::uint16_t event) {
    WorldEvents host(*this);
    EventVM vm(m_script.events, host);
    auto state = vm.start(event);
    while (state == EventVM::State::Question) {
        state = vm.answer(false);
    }
}

std::vector<std::string> World::takeMessages() {
    return std::exchange(m_messages, {});
}

bool World::update(float seconds) {
    const data::IndoorMapFiles* map = indoor();
    if (map == nullptr || !m_doors || !m_doors->update(seconds)) {
        return false;
    }
    m_collider.moveFaces(map->geometry, m_doors->vertices(), m_doors->movedFaces());
    return true;
}

Result<bool> World::crossEdge() {
    const data::OutdoorMapFiles* map = outdoor();
    if (map == nullptr) {
        return false;
    }
    const auto step = stepOut(m_body.placement.position, m_travel.edge);
    if (!step) {
        return false;
    }
    Vec3 held = m_body.placement.position;
    held.x = std::clamp(held.x, -m_travel.edge, m_travel.edge);
    held.y = std::clamp(held.y, -m_travel.edge, m_travel.edge);
    const auto neighbour = neighbourMap(m_file, *step);
    if (!neighbour || overWater(map->geometry, m_maps->tiles(), held)) {
        m_body.placement.position = held;
        return false;
    }
    const Placement arrival{.position = arrivalPosition(m_body.placement.position, *step, m_travel),
                            .yaw = m_body.placement.yaw};
    if (auto entered = enter(*neighbour, arrival); !entered) {
        return entered.error();
    }
    return true;
}

Result<StepResult> World::step(const MotionInput& input, const rules::Movement& movement, float seconds) {
    StepResult result;
    result.doorsMoved = update(seconds);
    stepParty(m_body, input, movement, seconds, surroundingsOf(*this, movement));
    auto crossed = crossEdge();
    if (!crossed) {
        return crossed.error();
    }
    result.mapChanged = crossed.value();
    return result;
}

} // namespace mm6r::game
