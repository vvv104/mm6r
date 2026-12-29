#pragma once

// The arrays of the world shader that are one for the whole frame, in the
// texels of a float texture (shaders/common/frame_data.sh) instead of its
// uniforms: bgfx's Vulkan copies every uniform of a shader for each draw into
// a buffer of 8 MB a frame, and these arrays made most of them.

#include "mm6r/render/indoor_scene.h"

#include <array>
#include <cstddef>
#include <optional>

namespace mm6r::render {

// Where each array begins, in texels (four floats); the same numbers as
// frame_data.sh.
inline constexpr std::size_t kFrameLightsAt = 0;                                   // xyz position, w radius
inline constexpr std::size_t kFrameBrightnessAt = kFrameLightsAt + kMaxLights;     // x 0..31, y sector + 1
inline constexpr std::size_t kFrameFireLightsAt = kFrameBrightnessAt + kMaxLights; // xyz position, w radius
inline constexpr std::size_t kFrameFireColoursAt = kFrameFireLightsAt + kMaxFireLights; // rgb
inline constexpr std::size_t kFrameDropsAt = kFrameFireColoursAt + kMaxFireLights; // IndoorLighting::drops
inline constexpr std::size_t kFrameShadowsAt = kFrameDropsAt + kMaxDrops; // the sun's matrices by columns
inline constexpr std::size_t kFrameDataTexels = kFrameShadowsAt + (4 * kShadowCascades);

using FrameData = std::array<float, 4 * kFrameDataTexels>;

// The texels of `lighting`; none when a draw with it reads none of them
// (unlit, and not a sprite with fires), so that it leaves the frame's as they
// are. A lighting passes all its lights and fires, the shader takes as many
// as its counts say (u_lighting, u_fireCount).
std::optional<FrameData> frameData(const IndoorLighting& lighting);

} // namespace mm6r::render
