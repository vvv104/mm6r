#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"
#include "mm6r/game/collision.h"
#include "mm6r/game/world.h"
#include "mm6r/rules/movement.h"

#include <functional>
#include <optional>

namespace mm6r::game {

// The ground under the party's feet: its height, whether it is steep (the
// party slides on it), whether it is water, and which way it faces.
struct Ground {
    float height = 0.0f;
    bool steep = false;
    bool water = false;
    Vec3 normal{0.0f, 0.0f, 1.0f};
};

// What surrounds the party (08-gameplay-systems.md): the ground under its
// feet, or nullopt where nothing is known to hold it (it then keeps its
// height); and, optionally, its feet pushed out of walls and obstacles, and
// the lowest ceiling above its feet.
struct Surroundings {
    std::function<std::optional<Ground>(Vec3)> ground{};
    std::function<Vec3(Vec3)> pushOut{};
    std::function<std::optional<float>(Vec3)> ceiling{};
    // Whether going from the first place to the second walks into a monster
    // (Collider::walksInto): the step is not taken at all.
    std::function<bool(Vec3, Vec3)> blocked{};
    // Whether there is a floor under (x, y) at all, up to the party's height
    // above its feet (indoors, read from the exe: a step over none is not
    // taken, and a party over none goes back to where it last had one);
    // empty where there always is (outdoors, the terrain).
    std::function<bool(Vec3)> floored{};
};

// Advances the party by `seconds` (08-gameplay-systems.md, read from the
// exe): turns, moves along its yaw and out of walls, slides on a steep
// slope, is stopped by a rise higher than a step, a passage lower than
// itself or, walking, the edge of water (a jump gets it onto water, and once
// there it walks on), jumps from the ground and bumps its head on ceilings,
// falls when the ground drops away faster than a 45-degree slope, lands.
// With `input.fly` it flies (08-gameplay-systems.md): rising or sinking at
// the movement's fly speed, by `rise` or by the jump pressed again in the
// air, it is in flight and keeps its height, no higher than the ceiling of
// flight; with `pitch` it goes forward the way the view looks; `land` or Fly
// gone ends the flight, and it falls; meeting the ground it lands. Returns
// how far it fell from its highest, landing this step; 0 if it did not land
// or `softLanding` was set.
float stepParty(PartyBody& body, const MotionInput& input, const rules::Movement& movement, float seconds,
                const Surroundings& around);

// The height of the terrain of `map` at (x, y), on the triangles it is drawn
// with (two per cell, split from the north-west corner); positions outside
// the map take the nearest edge; 0 for a map without terrain.
[[nodiscard]] float terrainHeight(const data::OdmMap& map, Vec3 position);
// Whether `position` is on the terrain of `map` (within 16 units of it), not
// on a model above it (a bridge, a building): what lies under the party then
// is the model's floor, not the terrain's tile.
[[nodiscard]] bool onTerrain(const data::OdmMap& map, Vec3 position);
// How far along `direction` (unit) from `eye` a ray meets the terrain of
// `map`, within `distance`; nullopt if it does not (or starts under it).
[[nodiscard]] std::optional<float> rayTerrain(const data::OdmMap& map, Vec3 eye, Vec3 direction,
                                              float distance);

// Whether the corners of the terrain triangle under (x, y) differ by more
// than `rise` (the exe's steep slope); false for a map without terrain.
[[nodiscard]] bool terrainSteep(const data::OdmMap& map, Vec3 position, float rise);
// The upward normal of the terrain triangle under (x, y).
[[nodiscard]] Vec3 terrainNormal(const data::OdmMap& map, Vec3 position);

// The surroundings of a party on an outdoor map: the ground is the higher of
// the terrain (steep beyond the maximum slope, water by its tile) and the
// floors of `collider` no higher than a step above the feet; walls and
// decorations push it out. The arguments must outlive the result.
[[nodiscard]] Surroundings outdoorSurroundings(const data::OdmMap& map, const data::TileTable& tiles,
                                               const Collider& collider, const rules::Movement& movement);

// The surroundings of a party on an indoor map: the ground is the highest
// floor of `collider` no higher than a step above the feet (none outside the
// rooms: the party keeps its height); walls, decorations and monsters push it
// out. The arguments must outlive the result.
[[nodiscard]] Surroundings indoorSurroundings(const Collider& collider, const rules::Movement& movement);

// The surroundings of the party in `world`: outdoorSurroundings or
// indoorSurroundings by its map; before a map, no ground and no walls.
// `world` and `movement` must outlive the result.
[[nodiscard]] Surroundings surroundingsOf(const World& world, const rules::Movement& movement);

} // namespace mm6r::game
