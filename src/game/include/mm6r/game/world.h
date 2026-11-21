#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/map_files.h"
#include "mm6r/game/collision.h"
#include "mm6r/game/map_source.h"

#include <string>
#include <string_view>
#include <variant>

namespace mm6r::game {

// Where the party stands: its feet in map units and its yaw in radians, 0
// along +x (east), counter-clockwise.
struct Placement {
    Vec3 position{0.0f};
    float yaw = 0.0f;
};

// The state of the game world (08-gameplay-systems.md): the current map, as
// its static part and initial state, and the party in it.
class World {
public:
    explicit World(const MapSource& maps) : m_maps(&maps) {}

    // Loads the map `file` (as MapStats.txt names it: <name>.odm or
    // <name>.blv, any letter case) and puts the party at `placement`. On
    // failure the world is left as it was.
    core::Result<void> enter(std::string_view file, Placement placement);

    // Lower-case file name of the current map; empty before the first enter.
    [[nodiscard]] const std::string& mapFile() const noexcept { return m_file; }

    // The current map, or nullptr when it is of the other kind (or none).
    [[nodiscard]] const data::OutdoorMapFiles* outdoor() const noexcept;
    [[nodiscard]] const data::IndoorMapFiles* indoor() const noexcept;

    // What the party collides with on the current map (empty indoors until
    // indoor collisions), and the terrain tiles of the map source.
    [[nodiscard]] const Collider& collider() const noexcept { return m_collider; }
    [[nodiscard]] const data::TileTable& tiles() const noexcept { return m_maps->tiles(); }

    [[nodiscard]] const Placement& party() const noexcept { return m_party; }
    void placeParty(Placement placement) noexcept { m_party = placement; }

    // On an outdoor map, a party past the edge of its square enters the
    // neighbour on that side, past a corner the diagonal one
    // (game/outdoor_grid.h). It is held inside at the
    // border of the world, and over water: the sea between maps cannot be
    // walked, not even with Water Walk, which ends before the journey does.
    // Returns true when the map changed.
    core::Result<bool> crossEdge();

private:
    const MapSource* m_maps;
    std::string m_file;
    std::variant<std::monostate, data::OutdoorMapFiles, data::IndoorMapFiles> m_map;
    Collider m_collider;
    Placement m_party;
};

} // namespace mm6r::game
