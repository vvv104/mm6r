#pragma once

#include "mm6r/core/types.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::assets {

// The light of our fires (05-rendering.md, the user's design): warm,
// flickering with the flame, added over the original's darkness; on a face
// by how it turns to the fire, on a sprite by half. It stands in for the
// original's own lights at those fires (their decorations' and the map's
// points by them), which are left out.

// The colour of a fire's light at its full strength, 0..1 a channel and
// more: the warm of a wood fire.
inline constexpr Vec3 kFireColour{1.25f, 0.68f, 0.3f};

// A fire's light for a frame: where it stands, how far it reaches, its
// colour as strong as it flickers now, its sector (0: none) and which fire
// of the map's it is, from 1 (0: none).
struct FireLight {
    Vec3 position{0.0f};
    float radius = 0.0f;
    Vec3 colour{0.0f};
    std::size_t sector = 0;
    std::size_t id = 0;
};

// How strong a fire with its own `seed` burns at `seconds`: about 1, from
// kFlickerLow to kFlickerHigh, changing smoothly a few times a second and
// never repeating in step.
inline constexpr float kFlickerLow = 0.75f;
inline constexpr float kFlickerHigh = 1.12f;
[[nodiscard]] float fireFlicker(double seconds, float seed);

// The light `lights` give a point: each its colour by (1 - d / radius)^2
// within its radius, on a face whose `normal` (any length) turns away from
// it none, toward it by the cosine; with a zero `normal` (a sprite, all
// sides at once) by half.
[[nodiscard]] Vec3 fireLightAt(Vec3 point, Vec3 normal, std::span<const FireLight> lights);

// The `count` lights nearest to `eye` among those in a flagged sector of
// `sectors` (all if `sectors` is empty; those in no sector always). When
// more are left out, the farthest taken fade out toward the nearest left
// out, by its distance less theirs over kFireFade of its distance (their
// colour so much weaker): a light coming in or going out of the count is
// all but dark, never switched on or off at once (the user's wish).
inline constexpr float kFireFade = 0.25f;
[[nodiscard]] std::vector<FireLight> nearestFireLights(std::span<const FireLight> lights,
                                                       const std::vector<bool>& sectors, Vec3 eye,
                                                       std::size_t count);

// A light of ours on an object that burns (a fire spell flying or bursting;
// ui/fires.json "objects", 05-rendering.md, the user's wish): its kind
// (dobjlist.bin's id), how far it reaches, in map units, and how strong, of
// kFireColour; and whether a ball of plasma of ours stands for its picture
// (render::FireEffects::drawBalls), as large. A burst of a ball (`burstOf`
// the ball's kind) is drawn as that ball swelling from its size to `grow`
// times it as its life goes, cooling and breaking up (burstBall). A ball
// that is a burning rock (`rock`, Meteor Shower's) is drawn as a dark rock
// glowing through its cracks, its fire torn back from where it flies `tail`
// times its radius; `trailFire` the share of its smoke's life that puffs
// still burn (a third for a fireball). A burst may open with a white flash
// (`flash`, as the original's picture of a meteor's burst). A ball that is
// not a rock but has a `tail` (Fire Bolt's) is a ragged lump of flame, its
// tongues torn back as long. A burst that rises (`rise`, Fire Bolt's, as its
// original's pictures) grows up from where it hit as a bush of flame
// tongues and breaks into dying sparks, instead of swelling as a ball. A
// ball or a burst is drawn `size` times as large as the original's picture.
// A burst that engulfs its target (`engulf`, Inferno's; the user's design)
// is fire welling up from under the monster it fell on and wrapping it
// whole as a drop, as large as the monster, going with it, for `life`
// seconds (longer than the object's own life: it is only seen), then
// dying down slowly.
struct ObjectLight {
    std::uint16_t object = 0;
    float light = 0.0f;
    float strength = 1.0f;
    bool ball = false;
    std::optional<std::uint16_t> burstOf{};
    float grow = 1.0f;
    bool rock = false;
    float tail = 0.0f;
    float trailFire = 1.0f / 3.0f;
    bool flash = false;
    float size = 1.0f;
    bool rise = false;
    bool engulf = false;
    float life = 0.0f;
};

// Whether `object` (a spell's, dobjlist.bin's id) or its burst (the next
// id) is drawn as a ball of plasma of ours: a ball, a burst of one, or a
// fire engulfing a monster (render::FireEffects::drawBalls), by `lights`.
[[nodiscard]] bool burnsAsPlasma(std::span<const ObjectLight> lights, std::uint16_t object);

// How large a burst of a ball of `radius` is, `age` of its life gone (0 to
// 1), swelling to `grow` times it: fast at first, slowing as it nears its
// largest (the user's design).
[[nodiscard]] float burstRadius(float radius, float grow, float age);

// The light of such an object for a frame, at `position`, flickering by
// `flicker`: whole while it flies; a burst's, `left` of its life left (1 to
// 0), flaring at its start and dying with it, its colour by `left` and its
// reach by half and half `left`.
[[nodiscard]] FireLight objectFireLight(const ObjectLight& kind, Vec3 position, std::optional<float> left,
                                        float flicker);

// Whether a light's reach (a ball of its radius) may show in a view from
// `eye` looking along `forward`, `right` its right and `up` its up (all of
// length 1), whose sides go out `wide` across and `high` up per unit ahead:
// not wholly behind the eye nor outside a side.
[[nodiscard]] bool lightInView(const FireLight& light, Vec3 eye, Vec3 forward, Vec3 right, Vec3 up,
                               float wide, float high);

} // namespace mm6r::assets
