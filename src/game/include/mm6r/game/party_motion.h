#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/odm.h"
#include "mm6r/game/world.h"
#include "mm6r/rules/movement.h"

#include <functional>
#include <optional>

namespace mm6r::game {

// What the player asks of the party in one step, each in -1..1: forward
// (+1) or back, strafe right (+1) or left, turn left (+1, counter-clockwise)
// or right; and a jump.
struct MotionInput {
    float forward = 0.0f;
    float strafe = 0.0f;
    float turn = 0.0f;
    bool jump = false;
};

// The party as a moving body: where it stands and how it is falling.
struct PartyBody {
    Placement placement;
    float verticalSpeed = 0.0f; // units per second, up positive
    bool onGround = true;
};

// The height of the ground under a position, or nullopt where nothing is
// known to hold the party (it then keeps its height).
using GroundHeight = std::function<std::optional<float>(Vec3)>;

// Advances the party by `seconds` (08-gameplay-systems.md): turns, moves along
// its yaw, jumps from the ground, falls when the ground drops away faster than
// a 45-degree slope, lands. Returns the speed it landed at this step, 0 if it
// did not land.
float stepParty(PartyBody& body, const MotionInput& input, const rules::Movement& movement, float seconds,
                const GroundHeight& ground);

// The height of the terrain of `map` at (x, y), on the triangles it is drawn
// with (two per cell, split from the north-west corner); positions outside
// the map take the nearest edge; 0 for a map without terrain.
[[nodiscard]] float terrainHeight(const data::OdmMap& map, Vec3 position);

} // namespace mm6r::game
