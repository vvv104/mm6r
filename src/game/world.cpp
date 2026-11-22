#include "mm6r/game/world.h"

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

} // namespace

Result<void> World::enter(std::string_view file, Placement placement) {
    std::string lower(file);
    std::ranges::transform(lower, lower.begin(), lowerAscii);
    const std::string_view name = std::string_view(lower).substr(0, lower.size() < 4 ? 0 : lower.size() - 4);
    if (lower.ends_with(".odm")) {
        auto map = m_maps->outdoor(name);
        if (!map) {
            return map.error();
        }
        m_collider =
            Collider::outdoor(map.value().geometry, m_maps->decorations(), map.value().state.monsters);
        m_doors.reset();
        m_map = std::move(map).value();
    } else if (lower.ends_with(".blv")) {
        auto map = m_maps->indoor(name);
        if (!map) {
            return map.error();
        }
        const auto& indoor = map.value();
        m_doors.emplace(indoor.geometry, indoor.state);
        m_collider = Collider::indoor(indoor.geometry, m_doors->vertices(), m_maps->decorations(),
                                      indoor.state.monsters);
        m_map = std::move(map).value();
    } else {
        return core::makeError("not a map file (*.odm or *.blv)", std::string(file));
    }
    m_file = std::move(lower);
    m_body = PartyBody{.placement = placement};
    return {};
}

const data::OutdoorMapFiles* World::outdoor() const noexcept {
    return std::get_if<data::OutdoorMapFiles>(&m_map);
}

const data::IndoorMapFiles* World::indoor() const noexcept {
    return std::get_if<data::IndoorMapFiles>(&m_map);
}

bool World::act(Vec3 eye, Vec3 direction, float reach) {
    const data::IndoorMapFiles* map = indoor();
    if (map == nullptr || !m_doors) {
        return false;
    }
    const auto face = faceAlongRay(map->geometry, m_doors->vertices(), eye, direction, reach);
    if (!face) {
        return false;
    }
    const auto door = m_doors->doorOfFace(*face);
    if (!door) {
        return false;
    }
    m_doors->toggle(*door);
    return true;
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
