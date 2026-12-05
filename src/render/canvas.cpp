#include "mm6r/render/canvas.h"

#include "mm6r/shaders/glass.h"
#include "mm6r/shaders/imgui.h"

#include <bgfx/bgfx.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <array>
#include <cstddef>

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
    bgfx::ProgramHandle glassProgram = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sceneSampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle glassPlace = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle glassScene = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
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
    auto glass = loadProgram(shaders::kShader_vs_glass, shaders::kShader_fs_glass);
    if (!glass) {
        bgfx::destroy(program.value());
        return glass.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->glassProgram = glass.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->sceneSampler = bgfx::createUniform("s_scene", bgfx::UniformType::Sampler);
    state->glassPlace = bgfx::createUniform("u_glass", bgfx::UniformType::Vec4);
    state->glassScene = bgfx::createUniform("u_glassScene", bgfx::UniformType::Vec4);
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
    bgfx::destroy(m_state->glassScene);
    bgfx::destroy(m_state->glassPlace);
    bgfx::destroy(m_state->sceneSampler);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->glassProgram);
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
               bgfx::TransientVertexBuffer& vertices, bgfx::TransientIndexBuffer& indices) {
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
        const float left = q.position.x;
        const float top = q.position.y;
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

} // namespace

void Canvas::draw(const Texture& texture, std::span<const Quad> quads, u32 rgba) {
    if (!texture.valid() || quads.empty()) {
        return;
    }
    bgfx::TransientVertexBuffer vertices;
    bgfx::TransientIndexBuffer indices;
    if (!fillQuads(m_state->layout, quads, rgba, vertices, indices)) {
        return; // out of transient memory this frame
    }
    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    bgfx::setState(kState);
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture.handle()});
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(&indices);
    bgfx::submit(kCanvasView, m_state->program);
}

void Canvas::fill(Vec2 position, Vec2 size, u32 rgba) {
    const std::array<Quad, 1> quad{Quad{.position = position, .size = size}};
    draw(m_state->white, quad, rgba);
}

void Canvas::glass(const Texture& facets, const Quad& quad, u32 rgba) {
    const bgfx::TextureHandle world = sceneTexture();
    if (!facets.valid() || !bgfx::isValid(world)) {
        return;
    }
    bgfx::TransientVertexBuffer vertices;
    bgfx::TransientIndexBuffer indices;
    if (!fillQuads(m_state->layout, std::span<const Quad>(&quad, 1), rgba, vertices, indices)) {
        return; // out of transient memory this frame
    }
    // Where the stone is in the world's picture (a share of the frame), and
    // which way that picture's rows run.
    const Vec2 frame(std::max(1, m_state->size.x), std::max(1, m_state->size.y));
    const std::array<float, 4> place{1.0f / frame.x, 1.0f / frame.y, quad.size.x / frame.x,
                                     quad.size.y / frame.y};
    const std::array<float, 4> rows{sceneFromBottom() ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
    bgfx::setUniform(m_state->glassPlace, place.data());
    bgfx::setUniform(m_state->glassScene, rows.data());
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_MSAA |
                   BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{facets.handle()});
    bgfx::setTexture(1, m_state->sceneSampler, world);
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(&indices);
    bgfx::submit(kCanvasView, m_state->glassProgram);
}

} // namespace mm6r::render
