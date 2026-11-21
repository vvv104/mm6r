#include "mm6r/render/sky_dome.h"

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/render/texture.h"
#include "mm6r/shaders/world.h"

#include <bgfx/bgfx.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "shader_program.h"
#include "world_lighting.h"

namespace mm6r::render {

namespace {

constexpr bgfx::ViewId kWorldView = 0;
constexpr float kRadius = 30000.0f;    // inside the camera's far plane
constexpr float kTileSize = 8000.0f;   // map units the sky texture spans
constexpr int kRings = 12;             // from the zenith to the horizon
constexpr int kSegments = 32;          // around
constexpr float kBelowHorizon = 0.15f; // radians the dome reaches below the horizon
constexpr float kFlatness = 0.2f;      // height of the dome / its radius: a cloud layer more than a sphere

} // namespace

struct SkyDome::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle color = BGFX_INVALID_HANDLE;
    LightingUniforms lighting;
    bgfx::VertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    Texture texture;
};

SkyDome::SkyDome(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<SkyDome>> SkyDome::create(std::span<const core::Image> levels) {
    auto program = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->color = bgfx::createUniform("u_color", bgfx::UniformType::Vec4);
    state->texture = Texture(levels, Texture::Filter::Point, Texture::Wrap::Repeat);

    // Rings of the dome from the zenith down to a little below the horizon.
    std::vector<assets::WorldVertex> vertices;
    std::vector<u16> indices;
    for (int ring = 0; ring <= kRings; ++ring) {
        const float elevation =
            (std::numbers::pi_v<float> / 2.0f) - (static_cast<float>(ring) / static_cast<float>(kRings) *
                                                  ((std::numbers::pi_v<float> / 2.0f) + kBelowHorizon));
        for (int segment = 0; segment <= kSegments; ++segment) {
            const float azimuth = static_cast<float>(segment) / static_cast<float>(kSegments) * 2.0f *
                                  std::numbers::pi_v<float>;
            const float x = kRadius * std::cos(elevation) * std::cos(azimuth);
            const float y = kRadius * std::cos(elevation) * std::sin(azimuth);
            const float z = kRadius * kFlatness * std::sin(elevation);
            vertices.push_back(
                {.x = x, .y = y, .z = z, .u = x / kTileSize, .v = -y / kTileSize, .darkness = 0.0f});
        }
    }
    constexpr int kRow = kSegments + 1;
    for (int ring = 0; ring < kRings; ++ring) {
        for (int segment = 0; segment < kSegments; ++segment) {
            const auto a = static_cast<u16>((ring * kRow) + segment);
            const auto b = static_cast<u16>(a + kRow);
            indices.insert(indices.end(), {a, b, static_cast<u16>(a + 1), static_cast<u16>(a + 1), b,
                                           static_cast<u16>(b + 1)});
        }
    }
    bgfx::VertexLayout layout;
    layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord1, 1, bgfx::AttribType::Float)
        .end();
    state->vertices = bgfx::createVertexBuffer(
        bgfx::copy(vertices.data(), static_cast<u32>(vertices.size() * sizeof(assets::WorldVertex))), layout);
    state->indices =
        bgfx::createIndexBuffer(bgfx::copy(indices.data(), static_cast<u32>(indices.size() * sizeof(u16))));
    return std::unique_ptr<SkyDome>(new SkyDome(std::move(state)));
}

SkyDome::~SkyDome() {
    bgfx::destroy(m_state->indices);
    bgfx::destroy(m_state->vertices);
    bgfx::destroy(m_state->color);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->program);
}

void SkyDome::draw(const Camera& camera) const {
    if (!m_state->texture.valid()) {
        return;
    }
    // The dome moves with the camera; the cloud layer moves with it too, as
    // if infinitely far.
    const glm::mat4 model = glm::translate(glm::mat4(1.0f), camera.position);
    bgfx::setTransform(glm::value_ptr(model));
    bgfx::setVertexBuffer(0, m_state->vertices);
    bgfx::setIndexBuffer(m_state->indices);
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{m_state->texture.handle()});
    constexpr std::array<float, 4> kWhite{1.0f, 1.0f, 1.0f, 1.0f};
    bgfx::setUniform(m_state->color, kWhite.data());
    m_state->lighting.set({.enabled = false, .lights = {}});
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_ALWAYS);
    bgfx::submit(kWorldView, m_state->program);
}

} // namespace mm6r::render
