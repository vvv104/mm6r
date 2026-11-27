#include "mm6r/render/outdoor_background.h"

#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/render/texture.h"
#include "mm6r/shaders/sky.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>

#include <array>
#include <cmath>

#include "shader_program.h"

namespace mm6r::render {

namespace {

constexpr bgfx::ViewId kWorldView = 0;
constexpr float kCloudHeight = 2500.0f;      // above the camera
constexpr float kCloudTextureSize = 8000.0f; // map units one sky texture covers
constexpr float kSeaLevel = 0.0f;            // the height of water cells
constexpr float kWaterTextureSize = 512.0f;  // one per terrain cell, as on the terrain

} // namespace

struct OutdoorBackground::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle skySampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle waterSampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle inverseViewProjection = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle eye = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle skyPlane = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle seaPlane = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle haze = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle hazeEdge = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle triangle = BGFX_INVALID_HANDLE;
    Texture sky;
    Texture water;
};

OutdoorBackground::OutdoorBackground(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<OutdoorBackground>>
OutdoorBackground::create(std::span<const core::Image> sky, std::span<const core::Image> water) {
    auto program = loadProgram(shaders::kShader_vs_sky, shaders::kShader_fs_sky);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->skySampler = bgfx::createUniform("s_sky", bgfx::UniformType::Sampler);
    state->waterSampler = bgfx::createUniform("s_water", bgfx::UniformType::Sampler);
    state->inverseViewProjection = bgfx::createUniform("u_inverseViewProjection", bgfx::UniformType::Mat4);
    state->eye = bgfx::createUniform("u_eye", bgfx::UniformType::Vec4);
    state->skyPlane = bgfx::createUniform("u_skyPlane", bgfx::UniformType::Vec4);
    state->seaPlane = bgfx::createUniform("u_seaPlane", bgfx::UniformType::Vec4);
    state->haze = bgfx::createUniform("u_haze", bgfx::UniformType::Vec4);
    state->hazeEdge = bgfx::createUniform("u_hazeEdge", bgfx::UniformType::Vec4);
    state->sky = Texture(sky, Texture::Filter::Point, Texture::Wrap::Repeat);
    state->water = Texture(water, Texture::Filter::Point, Texture::Wrap::Repeat);

    // One triangle covering the screen: (-1,-1), (3,-1), (-1,3).
    static constexpr std::array<float, 9> kTriangle{-1.0f, -1.0f, 0.0f, 3.0f, -1.0f, 0.0f, -1.0f, 3.0f, 0.0f};
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
    state->triangle = bgfx::createVertexBuffer(bgfx::makeRef(kTriangle.data(), sizeof(kTriangle)), layout);
    return std::unique_ptr<OutdoorBackground>(new OutdoorBackground(std::move(state)));
}

OutdoorBackground::~OutdoorBackground() {
    bgfx::destroy(m_state->triangle);
    bgfx::destroy(m_state->hazeEdge);
    bgfx::destroy(m_state->haze);
    bgfx::destroy(m_state->seaPlane);
    bgfx::destroy(m_state->skyPlane);
    bgfx::destroy(m_state->eye);
    bgfx::destroy(m_state->inverseViewProjection);
    bgfx::destroy(m_state->waterSampler);
    bgfx::destroy(m_state->skySampler);
    bgfx::destroy(m_state->program);
}

void OutdoorBackground::draw(const Camera& camera, IVec2 viewport, double seconds, Vec2 cloudFlow,
                             Vec2 waterFlow, float brightness, Vec3 haze) const {
    if (viewport.x <= 0 || viewport.y <= 0 || !m_state->sky.valid() || !m_state->water.valid()) {
        return;
    }
    const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    const glm::mat4 inverse =
        glm::inverse(camera.projection(aspect, bgfx::getCaps()->homogeneousDepth) * camera.view());
    const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, brightness};
    const auto offset = [seconds](float speed) {
        return static_cast<float>(std::fmod(static_cast<double>(speed) * seconds, 1.0));
    };
    const std::array<float, 4> skyPlane{kCloudHeight, kCloudTextureSize, offset(cloudFlow.x),
                                        offset(cloudFlow.y)};
    const std::array<float, 4> seaPlane{kSeaLevel, kWaterTextureSize, offset(waterFlow.x),
                                        offset(waterFlow.y)};
    bgfx::setUniform(m_state->inverseViewProjection, glm::value_ptr(inverse));
    bgfx::setUniform(m_state->eye, eye.data());
    bgfx::setUniform(m_state->skyPlane, skyPlane.data());
    bgfx::setUniform(m_state->seaPlane, seaPlane.data());
    const std::array<float, 4> hazeColour{haze.r, haze.g, haze.b, 1.0f};
    const std::array<float, 4> hazeEdge{assets::kMapEdge, assets::kHazeWidth, assets::kHazeSky, 0.0f};
    bgfx::setUniform(m_state->haze, hazeColour.data());
    bgfx::setUniform(m_state->hazeEdge, hazeEdge.data());
    bgfx::setTexture(0, m_state->skySampler, bgfx::TextureHandle{m_state->sky.handle()});
    bgfx::setTexture(1, m_state->waterSampler, bgfx::TextureHandle{m_state->water.handle()});
    bgfx::setVertexBuffer(0, m_state->triangle);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_ALWAYS);
    bgfx::submit(kWorldView, m_state->program);
}

} // namespace mm6r::render
