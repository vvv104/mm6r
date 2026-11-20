#include "mm6r/render/texture.h"

#include <bgfx/bgfx.h>

#include <utility>

namespace mm6r::render {

static_assert(sizeof(core::Rgba8) == 4, "Image pixels are uploaded as RGBA8");

Texture::Texture(const core::Image& image, Filter filter) {
    if (image.empty()) {
        return;
    }
    u64 flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    if (filter == Filter::Point) {
        flags |= BGFX_SAMPLER_POINT;
    }
    const auto& pixels = image.pixels();
    const auto bytes = static_cast<u32>(pixels.size() * sizeof(core::Rgba8));
    const bgfx::TextureHandle handle =
        bgfx::createTexture2D(static_cast<u16>(image.width()), static_cast<u16>(image.height()), false, 1,
                              bgfx::TextureFormat::RGBA8, flags, bgfx::copy(pixels.data(), bytes));
    if (bgfx::isValid(handle)) {
        m_handle = handle.idx;
        m_size = {static_cast<int>(image.width()), static_cast<int>(image.height())};
    }
}

Texture::~Texture() {
    release();
}

Texture::Texture(Texture&& other) noexcept
    : m_handle(std::exchange(other.m_handle, kInvalid)), m_size(std::exchange(other.m_size, IVec2{})) {}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        release();
        m_handle = std::exchange(other.m_handle, kInvalid);
        m_size = std::exchange(other.m_size, IVec2{});
    }
    return *this;
}

void Texture::release() noexcept {
    if (valid()) {
        bgfx::destroy(bgfx::TextureHandle{m_handle});
        m_handle = kInvalid;
        m_size = {};
    }
}

} // namespace mm6r::render
