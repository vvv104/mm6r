#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

#include <span>

namespace mm6r::render {

// A GPU texture made from RGBA8 images. Needs a live Renderer for its whole
// life. Move-only.
class Texture {
public:
    // Linear: smoothed near and, with levels, sharp at a slant (anisotropic),
    // the colour round a fully transparent pixel spread under it so that no
    // edge takes its background's colour. Point: each texel a square, near and far; between mip levels
    // blended, so that no line shows where one gives way to the next on a face seen at a slant.
    enum class Filter { Linear, Point };
    enum class Wrap { Clamp, Repeat };

    Texture() = default;
    // One level, clamped at the edges.
    Texture(const core::Image& image, Filter filter);
    // Mip-mapped: `levels` holds level 0 first, each level half the size of
    // the previous one; missing smaller levels down to 1x1 are made with
    // core::downsample.
    Texture(std::span<const core::Image> levels, Filter filter, Wrap wrap);
    ~Texture();

    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    [[nodiscard]] bool valid() const noexcept { return m_handle != kInvalid; }
    [[nodiscard]] IVec2 size() const noexcept { return m_size; }

    // bgfx texture handle index; also the identifier for ImGui::Image.
    [[nodiscard]] u16 handle() const noexcept { return m_handle; }
    [[nodiscard]] u64 imguiId() const noexcept { return m_handle; }

    // Apply the graphics setting at bind time so cached world textures can
    // switch filters without reloading. UI textures use their own samplers.
    static void setWorldFiltering(bool bilinear) noexcept;
    // World sampler flags, held at the edges
    // across u (`holdU`) and v (`holdV`) and repeated along the others: the
    // same texture bound to a second sampler for the faces that lie within
    // one copy of it (05-rendering.md).
    [[nodiscard]] u32 worldSampler(bool holdU, bool holdV) const noexcept;

private:
    static constexpr u16 kInvalid = 0xFFFF;

    void release() noexcept;

    u16 m_handle = kInvalid;
    IVec2 m_size{};
    u32 m_filter = 0; // the filter's sampler flags, no wrapping
};

} // namespace mm6r::render
