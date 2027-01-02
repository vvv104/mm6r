#include "mm6r/render/canvas.h"

#include "mm6r/assets/font_atlas.h"
#include "mm6r/shaders/dome.h"
#include "mm6r/shaders/gem.h"
#include "mm6r/shaders/imgui.h"
#include "mm6r/shaders/lacquer.h"
#include "mm6r/shaders/tube.h"

#include <bgfx/bgfx.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <stdexcept>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

using core::Result;

namespace {

struct Vertex {
    float x = 0.0f;
    float y = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    u32 abgr = 0;
};

// bgfx's packed colour (as bytes r, g, b, a in memory) from 0xRRGGBBAA.
u32 abgrOf(u32 rgba) {
    const u32 r = (rgba >> 24U) & 0xFFU;
    const u32 g = (rgba >> 16U) & 0xFFU;
    const u32 b = (rgba >> 8U) & 0xFFU;
    const u32 a = rgba & 0xFFU;
    return (a << 24U) | (b << 16U) | (g << 8U) | r;
}

} // namespace

struct Canvas::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle gemProgram = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle tubeProgram = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle domeProgram = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle lacquerProgram = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sceneSampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle gemPlace = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle gemScene = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle gemShape = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle gemMaterial = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle gemGlow = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle gemFaces = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle tubePlace = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle tubeScene = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle tubeLiquid = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle tubeShape = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle tubeGlow = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle domeShape = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle lacquerPose = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle lacquerShape = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
    bgfx::ProgramHandle chineseProgram = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle chineseTexture = BGFX_INVALID_HANDLE;
    Texture white; // 1x1, for fills
    IVec2 size{};  // of the frame this layer covers
};

Canvas::Canvas(std::unique_ptr<State> state) : m_state(std::move(state)) {}

Result<std::unique_ptr<Canvas>> Canvas::create() {
    // The vertices and pixels of the debug UI are those of any 2D layer.
    auto program = loadProgram(shaders::kShader_vs_imgui, shaders::kShader_fs_imgui);
    if (!program) {
        return program.error();
    }
    auto gem = loadProgram(shaders::kShader_vs_gem, shaders::kShader_fs_gem);
    if (!gem) {
        bgfx::destroy(program.value());
        return gem.error();
    }
    auto tube = loadProgram(shaders::kShader_vs_tube, shaders::kShader_fs_tube);
    if (!tube) {
        bgfx::destroy(gem.value());
        bgfx::destroy(program.value());
        return tube.error();
    }
    auto dome = loadProgram(shaders::kShader_vs_dome, shaders::kShader_fs_dome);
    if (!dome) {
        bgfx::destroy(tube.value());
        bgfx::destroy(gem.value());
        bgfx::destroy(program.value());
        return dome.error();
    }
    auto lacquer = loadProgram(shaders::kShader_vs_lacquer, shaders::kShader_fs_lacquer);
    if (!lacquer) {
        bgfx::destroy(dome.value());
        bgfx::destroy(tube.value());
        bgfx::destroy(gem.value());
        bgfx::destroy(program.value());
        return lacquer.error();
    }
    auto state = std::make_unique<State>();
    state->lacquerProgram = lacquer.value();
    state->domeProgram = dome.value();
    state->program = program.value();
    state->tubeProgram = tube.value();
    state->gemProgram = gem.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->sceneSampler = bgfx::createUniform("s_scene", bgfx::UniformType::Sampler);
    state->gemPlace = bgfx::createUniform("u_gemPlace", bgfx::UniformType::Vec4);
    state->gemScene = bgfx::createUniform("u_gemScene", bgfx::UniformType::Vec4);
    state->gemShape = bgfx::createUniform("u_gemShape", bgfx::UniformType::Vec4);
    state->gemMaterial = bgfx::createUniform("u_gemMaterial", bgfx::UniformType::Vec4);
    state->gemGlow = bgfx::createUniform("u_gemGlow", bgfx::UniformType::Vec4);
    state->gemFaces = bgfx::createUniform("u_gemFaces", bgfx::UniformType::Vec4, kMaxGemFaces);
    state->tubePlace = bgfx::createUniform("u_tubePlace", bgfx::UniformType::Vec4);
    state->tubeScene = bgfx::createUniform("u_tubeScene", bgfx::UniformType::Vec4);
    state->tubeLiquid = bgfx::createUniform("u_tubeLiquid", bgfx::UniformType::Vec4);
    state->tubeShape = bgfx::createUniform("u_tubeShape", bgfx::UniformType::Vec4);
    state->tubeGlow = bgfx::createUniform("u_tubeGlow", bgfx::UniformType::Vec4);
    state->domeShape = bgfx::createUniform("u_domeShape", bgfx::UniformType::Vec4);
    state->lacquerPose = bgfx::createUniform("u_lacquerPose", bgfx::UniformType::Vec4);
    state->lacquerShape = bgfx::createUniform("u_lacquerShape", bgfx::UniformType::Vec4);
    state->layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();
    core::Image white(1, 1);
    white.at(0, 0) = {.r = 255, .g = 255, .b = 255, .a = 255};
    state->white = Texture(white, Texture::Filter::Point);
    return std::unique_ptr<Canvas>(new Canvas(std::move(state)));
}

Canvas::~Canvas() {
    bgfx::destroy(m_state->lacquerShape);
    bgfx::destroy(m_state->lacquerPose);
    bgfx::destroy(m_state->domeShape);
    bgfx::destroy(m_state->tubeGlow);
    bgfx::destroy(m_state->tubeShape);
    bgfx::destroy(m_state->tubeLiquid);
    bgfx::destroy(m_state->tubeScene);
    bgfx::destroy(m_state->tubePlace);
    bgfx::destroy(m_state->gemFaces);
    bgfx::destroy(m_state->gemGlow);
    bgfx::destroy(m_state->gemMaterial);
    bgfx::destroy(m_state->gemShape);
    bgfx::destroy(m_state->gemScene);
    bgfx::destroy(m_state->gemPlace);
    bgfx::destroy(m_state->sceneSampler);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->lacquerProgram);
    bgfx::destroy(m_state->domeProgram);
    bgfx::destroy(m_state->tubeProgram);
    bgfx::destroy(m_state->gemProgram);
    if (bgfx::isValid(m_state->chineseTexture)) {
        bgfx::destroy(m_state->chineseTexture);
    }
    if (bgfx::isValid(m_state->chineseProgram)) {
        bgfx::destroy(m_state->chineseProgram);
    }
    bgfx::destroy(m_state->program);
}

void Canvas::begin(IVec2 size, IVec2 origin) {
    m_state->size = size;
    const glm::mat4 projection =
        glm::ortho(0.0f, static_cast<float>(size.x), static_cast<float>(size.y), 0.0f);
    bgfx::setViewName(kCanvasView, "ui");
    bgfx::setViewMode(kCanvasView, bgfx::ViewMode::Sequential);
    bgfx::setViewRect(kCanvasView, static_cast<u16>(origin.x), static_cast<u16>(origin.y),
                      static_cast<u16>(size.x), static_cast<u16>(size.y));
    bgfx::setViewTransform(kCanvasView, nullptr, glm::value_ptr(projection));
    bgfx::touch(kCanvasView);
}

namespace {

// Transient buffers of `quads` tinted by `rgba`; false when this frame's
// transient memory is out.
bool fillQuads(const bgfx::VertexLayout& layout, std::span<const Canvas::Quad> quads, u32 rgba,
               bgfx::TransientVertexBuffer& vertices, bgfx::TransientIndexBuffer& indices,
               float offset = 0.0f) {
    const auto vertexCount = static_cast<u32>(quads.size() * 4);
    const auto indexCount = static_cast<u32>(quads.size() * 6);
    if (bgfx::getAvailTransientVertexBuffer(vertexCount, layout) < vertexCount ||
        bgfx::getAvailTransientIndexBuffer(indexCount) < indexCount) {
        return false;
    }
    bgfx::allocTransientVertexBuffer(&vertices, vertexCount, layout);
    bgfx::allocTransientIndexBuffer(&indices, indexCount);
    auto* vertex = reinterpret_cast<Vertex*>(vertices.data);
    auto* index = reinterpret_cast<u16*>(indices.data);
    const u32 abgr = abgrOf(rgba);
    for (std::size_t i = 0; i < quads.size(); ++i) {
        const auto& q = quads[i];
        const float left = q.position.x + offset;
        const float top = q.position.y + offset;
        const float right = left + q.size.x;
        const float bottom = top + q.size.y;
        vertex[(i * 4) + 0] = {.x = left, .y = top, .u = q.uvMin.x, .v = q.uvMin.y, .abgr = abgr};
        vertex[(i * 4) + 1] = {.x = right, .y = top, .u = q.uvMax.x, .v = q.uvMin.y, .abgr = abgr};
        vertex[(i * 4) + 2] = {.x = right, .y = bottom, .u = q.uvMax.x, .v = q.uvMax.y, .abgr = abgr};
        vertex[(i * 4) + 3] = {.x = left, .y = bottom, .u = q.uvMin.x, .v = q.uvMax.y, .abgr = abgr};
        const auto base = static_cast<u16>(i * 4);
        const std::array<u16, 6> corners{0, 1, 2, 0, 2, 3};
        for (std::size_t k = 0; k < corners.size(); ++k) {
            index[(i * 6) + k] = static_cast<u16>(base + corners[k]);
        }
    }
    return true;
}

// The original bitmaps use point sampling like the Latin fonts. Only system fonts need mipmaps.
bgfx::TextureHandle uploadChinese() {
    const auto& image = assets::FontAtlas::chineseImage();
    const bool mipmaps = !assets::FontAtlas::usesOriginalChinese();
    const auto width = static_cast<u16>(image.width());
    const auto height = static_cast<u16>(image.height());
    bgfx::TextureInfo info{};
    bgfx::calcTextureSize(info, width, height, 1, false, mipmaps, 1, bgfx::TextureFormat::R8);
    auto* memory = bgfx::alloc(info.storageSize);
    auto* source = memory->data;
    for (std::size_t i = 0; i < image.pixels().size(); ++i) {
        source[i] = image.pixels()[i].a;
    }
    u32 w = width;
    u32 h = height;
    while (mipmaps && (w > 1 || h > 1)) {
        auto* next = source + w * h;
        const u32 nw = std::max(1U, w / 2);
        const u32 nh = std::max(1U, h / 2);
        for (u32 y = 0; y < nh; ++y) {
            const auto* top = source + 2 * y * w;
            const auto* bottom = h > 1 ? top + w : top;
            for (u32 x = 0; x < nw; ++x) {
                const auto left = 2 * x;
                const auto right = w > 1 ? left + 1 : left;
                next[y * nw + x] =
                    static_cast<u8>((top[left] + top[right] + bottom[left] + bottom[right] + 2) / 4);
            }
        }
        source = next;
        w = nw;
        h = nh;
    }
    u64 flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    if (!mipmaps) {
        flags |= BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT;
    }
    return bgfx::createTexture2D(width, height, mipmaps, 1, bgfx::TextureFormat::R8, flags, memory);
}

} // namespace

void Canvas::draw(const Texture& texture, std::span<const Quad> quads, u32 rgba, float shadowCellHeight) {
    if (!texture.valid() || quads.empty()) {
        return;
    }
    bgfx::TransientVertexBuffer vertices;
    bgfx::TransientIndexBuffer indices;
    if (!fillQuads(m_state->layout, quads, rgba, vertices, indices)) {
        return; // out of transient memory this frame
    }
    // No alpha into the window (Renderer's scene copy says why).
    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    // Keep mixed-script glyphs in draw order while sharing one vertex buffer.
    for (std::size_t begin = 0; begin < quads.size();) {
        const bool chinese = quads[begin].chinese;
        auto end = begin + 1;
        while (end < quads.size() && quads[end].chinese == chinese) {
            ++end;
        }
        if (chinese && !bgfx::isValid(m_state->chineseProgram)) {
            auto program = loadProgram(shaders::kShader_vs_imgui, shaders::kShader_fs_chinese);
            if (!program) {
                throw std::runtime_error(program.error().message);
            }
            m_state->chineseProgram = program.value();
            m_state->chineseTexture = uploadChinese();
        }
        const auto submitRun = [&](bgfx::TransientVertexBuffer& vb, bgfx::TransientIndexBuffer& ib,
                                   std::size_t first) {
            bgfx::setState(kState);
            bgfx::setTexture(0, m_state->sampler,
                             chinese ? m_state->chineseTexture : bgfx::TextureHandle{texture.handle()});
            bgfx::setVertexBuffer(0, &vb);
            bgfx::setIndexBuffer(&ib, static_cast<u32>(first * 6), static_cast<u32>((end - begin) * 6));
            render::submit(kCanvasView, chinese ? m_state->chineseProgram : m_state->program);
        };
        // Latin glyphs have their black shadow drawn in; light Chinese text
        // gets the same, by its cell (shadowsChinese).
        const float cellHeight = shadowCellHeight > 0.0f
                                     ? shadowCellHeight
                                     : (chinese && shadowsChinese(rgba) ? quads[begin].size.y : 0.0f);
        if (cellHeight > 0.0f) {
            bgfx::TransientVertexBuffer shadowVertices;
            bgfx::TransientIndexBuffer shadowIndices;
            const auto offset = static_cast<float>(textShadowOffset(cellHeight));
            if (fillQuads(m_state->layout, quads.subspan(begin, end - begin), rgba & 0xFFU, shadowVertices,
                          shadowIndices, offset)) {
                submitRun(shadowVertices, shadowIndices, 0);
            }
        }
        submitRun(vertices, indices, begin);
        begin = end;
    }
}

void Canvas::fill(Vec2 position, Vec2 size, u32 rgba) {
    const std::array<Quad, 1> quad{Quad{.position = position, .size = size}};
    draw(m_state->white, quad, rgba);
}

void Canvas::fill(std::span<const Quad> quads, u32 rgba) {
    draw(m_state->white, quads, rgba);
}

void Canvas::gem(const Gem& gem, const Quad& quad) {
    const bgfx::TextureHandle world = sceneTexture();
    if (gem.faces.empty() || gem.faces.size() > kMaxGemFaces || !bgfx::isValid(world) ||
        quad.size.x <= 0.0f) {
        return;
    }
    bgfx::TransientVertexBuffer vertices;
    bgfx::TransientIndexBuffer indices;
    if (!fillQuads(m_state->layout, std::span<const Quad>(&quad, 1), 0xFFFFFFFFU, vertices, indices)) {
        return; // out of transient memory this frame
    }
    // Where the stone is in the world's picture (a share of the frame), which
    // way that picture's rows run, the stone's units across and to a pixel.
    const Vec2 frame(std::max(1, m_state->size.x), std::max(1, m_state->size.y));
    const std::array<float, 4> place{1.0f / frame.x, 1.0f / frame.y, quad.size.x / frame.x,
                                     quad.size.y / frame.y};
    const std::array<float, 4> rows{sceneFromBottom() ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
    const std::array<float, 4> shape{gem.extent.x, gem.extent.y, static_cast<float>(gem.faces.size()),
                                     gem.extent.x / quad.size.x};
    const std::array<float, 4> material{gem.absorption.x, gem.absorption.y, gem.absorption.z, gem.refraction};
    bgfx::setUniform(m_state->gemPlace, place.data());
    bgfx::setUniform(m_state->gemScene, rows.data());
    bgfx::setUniform(m_state->gemShape, shape.data());
    bgfx::setUniform(m_state->gemMaterial, material.data());
    const std::array<float, 4> glow{gem.glow.x, gem.glow.y, gem.glow.z, std::max(gem.thickness, 1e-3f)};
    bgfx::setUniform(m_state->gemGlow, glow.data());
    bgfx::setUniform(m_state->gemFaces, gem.faces.data(), static_cast<u16>(gem.faces.size()));
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA |
                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
    bgfx::setTexture(0, m_state->sceneSampler, world);
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(&indices);
    render::submit(kCanvasView, m_state->gemProgram);
}

void Canvas::tube(const Texture& surface, const Quad& quad, float thickness, const Liquid& liquid) {
    const bgfx::TextureHandle world = sceneTexture();
    if (!surface.valid() || !bgfx::isValid(world) || quad.size.y <= 0.0f) {
        return;
    }
    bgfx::TransientVertexBuffer vertices;
    bgfx::TransientIndexBuffer indices;
    if (!fillQuads(m_state->layout, std::span<const Quad>(&quad, 1), 0xFFFFFFFFU, vertices, indices)) {
        return; // out of transient memory this frame
    }
    const Vec2 frame(std::max(1, m_state->size.x), std::max(1, m_state->size.y));
    const std::array<float, 4> place{1.0f / frame.x, 1.0f / frame.y, 0.0f, 0.0f};
    const std::array<float, 4> rows{sceneFromBottom() ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
    const std::array<float, 4> water{liquid.colour.x, liquid.colour.y, liquid.colour.z, liquid.level};
    const std::array<float, 4> shape{1.0f / quad.size.y, 0.0f, thickness / frame.x, thickness / frame.y};
    bgfx::setUniform(m_state->tubePlace, place.data());
    bgfx::setUniform(m_state->tubeScene, rows.data());
    bgfx::setUniform(m_state->tubeLiquid, water.data());
    const std::array<float, 4> glow{liquid.glow.x, liquid.glow.y, liquid.glow.z, 0.0f};
    bgfx::setUniform(m_state->tubeShape, shape.data());
    bgfx::setUniform(m_state->tubeGlow, glow.data());
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA |
                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{surface.handle()});
    bgfx::setTexture(1, m_state->sceneSampler, world);
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(&indices);
    render::submit(kCanvasView, m_state->tubeProgram);
}

void Canvas::dome(const Quad& quad, float height, float roundness) {
    if (quad.size.x <= 0.0f) {
        return;
    }
    bgfx::TransientVertexBuffer vertices;
    bgfx::TransientIndexBuffer indices;
    if (!fillQuads(m_state->layout, std::span<const Quad>(&quad, 1), 0xFFFFFFFFU, vertices, indices)) {
        return; // out of transient memory this frame
    }
    const std::array<float, 4> shape{2.0f / quad.size.x, height, std::max(2.0f, roundness), 0.0f};
    bgfx::setUniform(m_state->domeShape, shape.data());
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA |
                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(&indices);
    render::submit(kCanvasView, m_state->domeProgram);
}

void Canvas::lacquer(const Texture& cover, const Quad& quad, float angle, float shadow) {
    if (!cover.valid() || quad.size.x <= 0.0f || quad.size.y <= 0.0f) {
        return;
    }
    bgfx::TransientVertexBuffer vertices;
    bgfx::TransientIndexBuffer indices;
    if (!fillQuads(m_state->layout, std::span<const Quad>(&quad, 1), 0xFFFFFFFFU, vertices, indices)) {
        return; // out of transient memory this frame
    }
    const std::array<float, 4> pose{std::cos(angle), std::sin(angle), shadow / quad.size.x,
                                    shadow / quad.size.y};
    constexpr float kSoftness = 0.9f; // of the offset
    constexpr float kDarkness = 0.55f;
    const std::array<float, 4> shape{kSoftness * shadow / quad.size.x, kDarkness, 0.0f, 0.0f};
    bgfx::setUniform(m_state->lacquerPose, pose.data());
    bgfx::setUniform(m_state->lacquerShape, shape.data());
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA |
                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{cover.handle()});
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(&indices);
    render::submit(kCanvasView, m_state->lacquerProgram);
}

} // namespace mm6r::render
