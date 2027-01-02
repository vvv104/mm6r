#include "mm6r/render/texture.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

namespace mm6r::render {

static_assert(sizeof(core::Rgba8) == 4, "Image pixels are uploaded as RGBA8");

namespace {

bool worldFiltering = true;

u64 samplerFlags(Texture::Filter filter, Texture::Wrap wrap, bool levels) {
    u64 flags = 0;
    if (wrap == Texture::Wrap::Clamp) {
        flags |= BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    }
    if (filter == Texture::Filter::Point) {
        flags |= BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT;
    } else if (levels) {
        // Sharp on a face seen at a slant, a road or a wall far off.
        flags |= BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
    }
    return flags;
}

// `image` with the colour of its picture under its fully transparent pixels
// when it is smoothed, so that no edge takes its background's colour.
core::Image smoothable(const core::Image& image, Texture::Filter filter) {
    core::Image out = image;
    if (filter == Texture::Filter::Linear &&
        std::ranges::any_of(image.pixels(), [](const core::Rgba8& pixel) { return pixel.a == 0; })) {
        core::bleedIntoTransparent(out);
    }
    return out;
}

// Level 0 first, every level half the previous one, down to 1x1.
std::vector<core::Image> mipChain(std::span<const core::Image> levels) {
    std::vector<core::Image> chain;
    chain.push_back(levels.front());
    while (chain.back().width() > 1 || chain.back().height() > 1) {
        const core::Image& last = chain.back();
        const u32 width = std::max<u32>(last.width() / 2, 1);
        const u32 height = std::max<u32>(last.height() / 2, 1);
        const std::size_t next = chain.size();
        if (next < levels.size() && levels[next].width() == width && levels[next].height() == height) {
            chain.push_back(levels[next]);
        } else {
            chain.push_back(core::downsample(last));
        }
    }
    return chain;
}

} // namespace

Texture::Texture(const core::Image& image, Filter filter) {
    if (image.empty()) {
        return;
    }
    const core::Image picture = smoothable(image, filter);
    const auto& pixels = picture.pixels();
    const auto bytes = static_cast<u32>(pixels.size() * sizeof(core::Rgba8));
    const bgfx::TextureHandle handle =
        bgfx::createTexture2D(static_cast<u16>(image.width()), static_cast<u16>(image.height()), false, 1,
                              bgfx::TextureFormat::RGBA8, samplerFlags(filter, Wrap::Clamp, false),
                              bgfx::copy(pixels.data(), bytes));
    if (bgfx::isValid(handle)) {
        m_handle = handle.idx;
        m_size = {static_cast<int>(image.width()), static_cast<int>(image.height())};
        m_filter = static_cast<u32>(samplerFlags(filter, Wrap::Repeat, false));
    }
}

Texture::Texture(std::span<const core::Image> levels, Filter filter, Wrap wrap) {
    if (levels.empty() || levels.front().empty()) {
        return;
    }
    std::vector<core::Image> pictures;
    pictures.reserve(levels.size());
    for (const auto& level : levels) {
        pictures.push_back(smoothable(level, filter));
    }
    const auto chain = mipChain(pictures);
    std::size_t total = 0;
    for (const auto& level : chain) {
        total += level.pixels().size() * sizeof(core::Rgba8);
    }
    const bgfx::Memory* memory = bgfx::alloc(static_cast<u32>(total));
    std::size_t offset = 0;
    for (const auto& level : chain) {
        const std::size_t size = level.pixels().size() * sizeof(core::Rgba8);
        std::memcpy(memory->data + offset, level.pixels().data(), size);
        offset += size;
    }
    const core::Image& base = chain.front();
    const bgfx::TextureHandle handle =
        bgfx::createTexture2D(static_cast<u16>(base.width()), static_cast<u16>(base.height()), true, 1,
                              bgfx::TextureFormat::RGBA8, samplerFlags(filter, wrap, true), memory);
    if (bgfx::isValid(handle)) {
        m_handle = handle.idx;
        m_size = {static_cast<int>(base.width()), static_cast<int>(base.height())};
        m_filter = static_cast<u32>(samplerFlags(filter, Wrap::Repeat, true));
    }
}

void Texture::setWorldFiltering(bool bilinear) noexcept {
    worldFiltering = bilinear;
}

u32 Texture::worldSampler(bool holdU, bool holdV) const noexcept {
    u32 flags = worldFiltering ? m_filter : BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT;
    if (holdU) {
        flags |= BGFX_SAMPLER_U_CLAMP;
    }
    if (holdV) {
        flags |= BGFX_SAMPLER_V_CLAMP;
    }
    return flags;
}

Texture::~Texture() {
    release();
}

Texture::Texture(Texture&& other) noexcept
    : m_handle(std::exchange(other.m_handle, kInvalid)), m_size(std::exchange(other.m_size, IVec2{})),
      m_filter(std::exchange(other.m_filter, 0U)) {}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        release();
        m_handle = std::exchange(other.m_handle, kInvalid);
        m_size = std::exchange(other.m_size, IVec2{});
        m_filter = std::exchange(other.m_filter, 0U);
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
