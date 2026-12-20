#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

#include <optional>
#include <span>

namespace mm6r::assets {

// Decorations that stand in the water outdoors (05-rendering.md): the
// original drew a sea rock's surf round its foot into its pictures, its only
// animation, which looked right on the original's textured water and looks
// painted on ours; and every decoration stood on the water as on a floor.
// Ours sinks each into the water and takes the surf out of its pictures; the
// water's own foam washes round it (landDistance's islets).

// The row (from the top) of a group's pictures `frames`, all of one size,
// where the water meets what stands in it: the first where at least half the
// opaque pixels change from frame to frame, the surf being their only
// animation; none unless the rows above it hardly change (a burning rock
// flickers all over, a buoy bobs) and it lies in the lower half.
[[nodiscard]] std::optional<u32> surfLine(std::span<const core::Image> frames);

// `frame` with every pixel that changes across `frames` (its group's, all of
// its size) made transparent: the surf, nothing of the rock.
[[nodiscard]] core::Image withoutSurf(const core::Image& frame, std::span<const core::Image> frames);

// How a decoration standing in the water lies in it: how far it is sunk and
// how wide it is at the water, in map units, and whether its pictures lose
// their surf (withoutSurf).
struct InWater {
    float sink = 0.0f;
    float radius = 0.0f;
    bool surf = false;
};

// For a decoration whose group's pictures are `frames` (view 0, in order),
// `scale` map units a pixel: with surf, sunk to its surfLine; otherwise (a
// ship, a buoy) sunk to its keelLine, its rounded bottom under the water,
// with no radius (the shore takes no islet of it). The radius is half the width of what is
// left at the water: the lowest row of unchanging pixels at or above the line.
// The row of `picture` where its rounded bottom ends: going up from its
// lowest seen row, the last before the width its seen pixels span grows by
// no more than 2 pixels or 4% of the widest a row (its sides upright); its
// lowest seen row if none; none for no seen pixel.
[[nodiscard]] std::optional<u32> keelLine(const core::Image& picture);

[[nodiscard]] std::optional<InWater> standInWater(std::span<const core::Image> frames, float scale);

// A fountain (a decoration standing in a model's water, a pool): the
// original drew its falling water into its pictures, the only thing that
// changes among them. Ours draws those pixels as water (shaders/world: the
// sky mirrored by the running water, the sun's glint), marked by this alpha
// (seen, as at least half is), and rings of ripples spread on the pool where
// it falls (05-rendering.md).
inline constexpr u8 kFallingWaterAlpha = 200;

// `frame` with every seen pixel that changes across `frames` (its group's,
// all of its size) marked as falling water by kFallingWaterAlpha.
[[nodiscard]] core::Image withFallingWater(const core::Image& frame, std::span<const core::Image> frames);

// How far from its middle the falling water of a decoration whose group's
// pictures are `frames` (view 0), `scale` map units a pixel, meets the pool:
// half the width the changing pixels span in its lowest tenth of rows; none
// if its pictures do not change there.
[[nodiscard]] std::optional<float> fallRadius(std::span<const core::Image> frames, float scale);

} // namespace mm6r::assets
