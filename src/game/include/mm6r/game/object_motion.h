#pragma once

#include "mm6r/core/types.h"
#include "mm6r/game/party_motion.h"
#include "mm6r/rules/objects.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>

namespace mm6r::game {

// Something flying or rolling on a map (08): where its bottom is, how fast
// it goes (units a second) and whether it bounces (dobjlist.bin's flag).
struct FlyingObject {
    Vec3 position{0.0f};
    Vec3 velocity{0.0f};
    bool bounces = false;
};

// What surrounds an object: the ground under a point (nullopt where nothing
// holds it), a point moved out of the walls and obstacles it is in, the
// lowest ceiling above a point.
struct ObjectSurroundings {
    std::function<std::optional<Ground>(Vec3)> ground;
    std::function<Vec3(Vec3)> pushOut;
    std::function<std::optional<float>(Vec3)> ceiling;
};

enum class ObjectState : std::uint8_t {
    Moving,
    Resting, // come to rest on the ground
    Sunk,    // fell into water: gone
};

// Moves `object` on by `seconds` as the exe moves objects (rules::ObjectRules,
// read from the exe): on the ground it slows and stops, sliding down a steep
// one; in the air it falls; it turns back off walls and ceilings and lands
// on floors, bouncing if it does. `height` is the object's own, for ceilings.
ObjectState stepObject(FlyingObject& object, const ObjectSurroundings& around, float height, float radius,
                       float seconds, const rules::ObjectRules& rules);

// An upright cylinder a missile can strike: its bottom's middle and size.
struct Target {
    Vec3 base{0.0f};
    float radius = 0.0f;
    float height = 0.0f;
};

enum class MissileState : std::uint8_t {
    Flying,
    Struck,       // met a wall, a floor, a ceiling or the end of the map
    StruckTarget, // met one of the targets
    Sunk,         // fell into water
};

// Where a missile's flight ended: its state, and with StruckTarget the index
// of the target met.
struct MissileStep {
    MissileState state = MissileState::Flying;
    std::size_t target = 0;
};

// Moves a missile straight on by `seconds`, as the exe moves objects that do
// not fall (dobjlist.bin's flag 0x20), in steps no longer than half its
// radius; it stops where it strikes something (`object.position` is then
// the place): a wall, or the first of `targets` it meets. Nothing else
// stops it (monsters' missiles pass through monsters).
MissileStep flyMissile(FlyingObject& object, const ObjectSurroundings& around, float height, float radius,
                       float seconds, std::span<const Target> targets);

} // namespace mm6r::game
