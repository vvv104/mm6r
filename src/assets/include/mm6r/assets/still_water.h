#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/assets/trails.h"
#include "mm6r/core/result.h"
#include "mm6r/data/blv.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// The still water of the dungeons (05-rendering.md, the user's design): the
// pools of an indoor map lie still, no waves, only swaying a little, and
// now and then a drop falls into them and rings spread from it. Which faces
// are such water is ours to say (ui/water.json): the faces of those
// textures, whose names the original's data has (its "fluid" faces are
// lava and the sky too).

// The names of the textures of still water from the text of ui/water.json
// (`source` names it in errors): its "still" list, lower case. No list:
// none.
core::Result<std::vector<std::string>> parseStillWater(std::string_view text, std::string_view source);

// The stone a pool of `water` (a texture's name, any case) is made of, its
// bottom under the water drawn of it: of the faces of `map` that share an
// edge with a face of that texture, not themselves water of `still`, the
// texture most of them bear (the first such in the map at a tie); empty if
// none.
[[nodiscard]] std::string poolStone(const data::BlvMap& map, std::string_view water,
                                    std::span<const std::string> still);

// Marks the batches of `mesh` whose texture is one of `textures` (lower
// case; a batch's texture of any case) as water, each with its pool's stone
// (poolStone) as its bottom when `map` is given.
void markStillWater(WorldMesh& mesh, std::span<const std::string> textures,
                    const data::BlvMap* map = nullptr);

// A pool of still water (a face): the sector it lies in, its level, its
// middle, its outline across (x, y) and the area within it.
struct StillPool {
    u16 sector = 0;
    float level = 0.0f;
    Vec3 middle{0.0f};
    std::vector<Vec2> outline{};
    float area = 0.0f;
};

// The faces of `map` of the textures of still water `textures`, as pools.
[[nodiscard]] std::vector<StillPool> stillPools(const data::BlvMap& map,
                                                std::span<const std::string> textures);

// The level the water mirrors the world at this frame: that of the pool
// nearest `eye` of those in a sector seen (`seen`, by sector) lying below
// it; none if none.
// A drop fallen into a pool: where (x, y), how long ago (seconds) and how
// strong its rings are (1: a drop's); `stirred` for rings stirred by a thing
// flying by, not a drop.
struct StillDrop {
    Vec2 place{0.0f};
    float age = 0.0f;
    float strength = 1.0f;
    bool stirred = false;
};

// How long a drop's rings are seen (seconds).
inline constexpr float kDropLife = 4.5f;
// The water stirred by a thing flying over or by it (a fireball): from as
// high above a pool and as far from it across, for as long (seconds).
inline constexpr float kWakeHeight = 400.0f;
// How strong its rings are just over the water, as against a drop's 1 (the
// user saw none at 1 and 320).
inline constexpr float kWakeStrength = 2.5f;
inline constexpr float kWakeReach = 160.0f;
inline constexpr float kWakeLife = 2.0f;
// How much older than its mark a wake's rings are taken, so that they come
// already spread a little, soon after the ball and not long behind it (the
// user saw them come too late from a point).
inline constexpr float kWakeLead = 0.4f;

// The drops fallen into `pools` in a sector seen (`seen`, by sector) within
// kDropLife before `seconds`, the nearest `eye` first, `most` at most: in each
// pool, in each second, a drop by chance, the more the larger the pool (one
// in about 3 seconds in 100 000 square units), at a place of its own within
// its outline; the same for the same `seconds`. With them the rings stirred
// by the things flying by (`wakes`, their trails' marks): each mark within
// kWakeHeight above a pool seen and kWakeReach of it across, kWakeLife old
// at most, rings from under it (by a pool, coming into it from its edge),
// the stronger the lower it flew.
[[nodiscard]] std::vector<StillDrop> stillDrops(std::span<const StillPool> pools,
                                                const std::vector<bool>& seen, double seconds, Vec3 eye,
                                                std::size_t most, std::span<const TrailMark> wakes = {});

[[nodiscard]] std::optional<float> mirrorLevel(std::span<const StillPool> pools,
                                               const std::vector<bool>& seen, Vec3 eye);

} // namespace mm6r::assets
