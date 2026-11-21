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
        m_map = std::move(map).value();
    } else if (lower.ends_with(".blv")) {
        auto map = m_maps->indoor(name);
        if (!map) {
            return map.error();
        }
        m_map = std::move(map).value();
    } else {
        return core::makeError("not a map file (*.odm or *.blv)", std::string(file));
    }
    m_file = std::move(lower);
    m_party = placement;
    return {};
}

const data::OutdoorMapFiles* World::outdoor() const noexcept {
    return std::get_if<data::OutdoorMapFiles>(&m_map);
}

const data::IndoorMapFiles* World::indoor() const noexcept {
    return std::get_if<data::IndoorMapFiles>(&m_map);
}

std::optional<float> World::groundHeight(Vec3 position) const {
    if (const data::OutdoorMapFiles* map = outdoor()) {
        return terrainHeight(map->geometry, position);
    }
    return std::nullopt;
}

Result<bool> World::crossEdge() {
    const data::OutdoorMapFiles* map = outdoor();
    if (map == nullptr) {
        return false;
    }
    const auto step = stepOut(m_party.position);
    if (!step) {
        return false;
    }
    Vec3 held = m_party.position;
    held.x = std::clamp(held.x, -kOutdoorHalfSize, kOutdoorHalfSize);
    held.y = std::clamp(held.y, -kOutdoorHalfSize, kOutdoorHalfSize);
    const auto neighbour = neighbourMap(m_file, *step);
    if (!neighbour || overWater(map->geometry, m_maps->tiles(), held)) {
        m_party.position = held;
        return false;
    }
    const Placement arrival{.position = arrivalPosition(m_party.position, *step), .yaw = m_party.yaw};
    if (auto entered = enter(*neighbour, arrival); !entered) {
        return entered.error();
    }
    return true;
}

} // namespace mm6r::game
