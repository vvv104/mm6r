#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

namespace mm6r::render {

// A GPU texture made from an RGBA8 image. Needs a live Renderer for its whole
// life. Move-only.
class Texture {
public:
    enum class Filter { Linear, Point };

    Texture() = default;
    Texture(const core::Image& image, Filter filter);
    ~Texture();

    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    [[nodiscard]] bool valid() const noexcept { return m_handle != kInvalid; }
    [[nodiscard]] IVec2 size() const noexcept { return m_size; }

    // Identifier for ImGui::Image (ImTextureID).
    [[nodiscard]] u64 imguiId() const noexcept { return m_handle; }

private:
    static constexpr u16 kInvalid = 0xFFFF;

    void release() noexcept;

    u16 m_handle = kInvalid;
    IVec2 m_size{};
};

} // namespace mm6r::render
