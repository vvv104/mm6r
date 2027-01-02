#include "mm6r/render/outdoor_background.h"

#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/render/sea_waves.h"
#include "mm6r/render/texture.h"
#include "mm6r/shaders/sky.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/matrix.hpp>

#include <array>
#include <cmath>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

namespace {

constexpr float kSeaLevel = 0.0f;           // the height of water cells
constexpr float kWaterTextureSize = 512.0f; // one per terrain cell, as on the terrain
constexpr u8 kWaveStage = 7;                // s_waves (water.sh)

} // namespace

struct OutdoorBackground::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle waterSampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle inverseViewProjection = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle eye = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle skyPlane = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle seaPlane = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle fog = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle fogEdge = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle mist = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle mistRange = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sun = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle moon = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle moonLight = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle clouds = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle stars = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle waterLook = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle waterColourUniform = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle wavesUniform = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle waveTurnsUniform = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle waveSampler = BGFX_INVALID_HANDLE;
    SeaWaves waves;
    Vec3 waterColour{0.0f};
    bgfx::VertexBufferHandle triangle = BGFX_INVALID_HANDLE;
    Texture water;
};

OutdoorBackground::OutdoorBackground(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<OutdoorBackground>>
OutdoorBackground::create(std::span<const core::Image> water) {
    auto program = loadProgram(shaders::kShader_vs_sky, shaders::kShader_fs_sky);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->waterSampler = bgfx::createUniform("s_water", bgfx::UniformType::Sampler);
    state->inverseViewProjection = bgfx::createUniform("u_inverseViewProjection", bgfx::UniformType::Mat4);
    state->eye = bgfx::createUniform("u_eye", bgfx::UniformType::Vec4);
    state->skyPlane = bgfx::createUniform("u_skyPlane", bgfx::UniformType::Vec4);
    state->seaPlane = bgfx::createUniform("u_seaPlane", bgfx::UniformType::Vec4);
    state->fog = bgfx::createUniform("u_fog", bgfx::UniformType::Vec4);
    state->fogEdge = bgfx::createUniform("u_fogEdge", bgfx::UniformType::Vec4);
    state->mist = bgfx::createUniform("u_mist", bgfx::UniformType::Vec4);
    state->mistRange = bgfx::createUniform("u_mistRange", bgfx::UniformType::Vec4);
    state->sun = bgfx::createUniform("u_sun", bgfx::UniformType::Vec4);
    state->moon = bgfx::createUniform("u_moon", bgfx::UniformType::Vec4);
    state->moonLight = bgfx::createUniform("u_moonLight", bgfx::UniformType::Vec4);
    state->clouds = bgfx::createUniform("u_clouds", bgfx::UniformType::Vec4);
    state->stars = bgfx::createUniform("u_stars", bgfx::UniformType::Vec4, 3);
    state->waterLook = bgfx::createUniform("u_water", bgfx::UniformType::Vec4);
    state->waterColourUniform = bgfx::createUniform("u_waterColour", bgfx::UniformType::Vec4);
    state->wavesUniform = bgfx::createUniform("u_waves", bgfx::UniformType::Vec4);
    state->waveTurnsUniform = bgfx::createUniform("u_waveTurns", bgfx::UniformType::Vec4);
    state->waveSampler = bgfx::createUniform("s_waves", bgfx::UniformType::Sampler);
    state->waterColour = water.empty() ? Vec3(0.0f) : meanColour(water.front());
    state->water = Texture(water, Texture::Filter::Linear, Texture::Wrap::Repeat);

    // One triangle covering the screen: (-1,-1), (3,-1), (-1,3).
    static constexpr std::array<float, 9> kTriangle{-1.0f, -1.0f, 0.0f, 3.0f, -1.0f, 0.0f, -1.0f, 3.0f, 0.0f};
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
    state->triangle = bgfx::createVertexBuffer(bgfx::makeRef(kTriangle.data(), sizeof(kTriangle)), layout);
    return std::unique_ptr<OutdoorBackground>(new OutdoorBackground(std::move(state)));
}

OutdoorBackground::~OutdoorBackground() {
    bgfx::destroy(m_state->triangle);
    bgfx::destroy(m_state->clouds);
    bgfx::destroy(m_state->waveSampler);
    bgfx::destroy(m_state->waveTurnsUniform);
    bgfx::destroy(m_state->wavesUniform);
    bgfx::destroy(m_state->waterColourUniform);
    bgfx::destroy(m_state->waterLook);
    bgfx::destroy(m_state->stars);
    bgfx::destroy(m_state->moonLight);
    bgfx::destroy(m_state->moon);
    bgfx::destroy(m_state->sun);
    bgfx::destroy(m_state->mistRange);
    bgfx::destroy(m_state->mist);
    bgfx::destroy(m_state->fogEdge);
    bgfx::destroy(m_state->fog);
    bgfx::destroy(m_state->seaPlane);
    bgfx::destroy(m_state->skyPlane);
    bgfx::destroy(m_state->eye);
    bgfx::destroy(m_state->inverseViewProjection);
    bgfx::destroy(m_state->waterSampler);
    bgfx::destroy(m_state->program);
}

Vec3 meanColour(const core::Image& image) {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    std::size_t count = 0;
    for (const auto& pixel : image.pixels()) {
        if (pixel.a == 0) {
            continue;
        }
        r += pixel.r;
        g += pixel.g;
        b += pixel.b;
        ++count;
    }
    if (count == 0) {
        return Vec3(0.0f);
    }
    const double scale = 255.0 * static_cast<double>(count);
    return {static_cast<float>(r / scale), static_cast<float>(g / scale), static_cast<float>(b / scale)};
}

void driftClouds(SkyLook& sky, float size, float cover, Vec2 wind, double seconds) {
    // Small clouds a cell in 6000 map units, large in 20000.
    constexpr float kSmall = 1.0f / 6000.0f;
    constexpr float kLarge = 1.0f / 20000.0f;
    sky.cloudSize = size;
    sky.cover = cover;
    sky.cloudScale = kSmall + (kLarge - kSmall) * size;
    const auto within = [](double value, double span) {
        const double left = std::fmod(value, span);
        return left < 0.0 ? left + span : left;
    };
    const double cells = static_cast<double>(sky.cloudScale) * seconds;
    sky.cloudDrift = Vec2(static_cast<float>(within(static_cast<double>(sky.cloudDrift.x) -
                                                        (static_cast<double>(wind.x) * cells),
                                                    static_cast<double>(kCloudSpan))),
                          static_cast<float>(within(static_cast<double>(sky.cloudDrift.y) -
                                                        (static_cast<double>(wind.y) * cells),
                                                    static_cast<double>(kCloudSpan))));
    sky.cloudSeconds = within(sky.cloudSeconds + seconds, kCloudShapeSpan);
}

void OutdoorBackground::draw(const Camera& camera, IVec2 viewport, double seconds, const SkyLook& sky,
                             Vec2 waterFlow, float brightness, Vec4 fog, Vec2 fogEdge, Vec4 mist,
                             Vec2 mistRange) const {
    if (viewport.x <= 0 || viewport.y <= 0 || !m_state->water.valid()) {
        return;
    }
    const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    const glm::mat4 inverse =
        glm::inverse(camera.projection(aspect, bgfx::getCaps()->homogeneousDepth) * camera.view());
    const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, brightness};
    const auto offset = [seconds](float speed) {
        return static_cast<float>(std::fmod(static_cast<double>(speed) * seconds, 1.0));
    };
    const std::array<float, 4> skyPlane{kCloudHeight, sky.cloudScale, sky.cloudDrift.x, sky.cloudDrift.y};
    const std::array<float, 4> seaPlane{kSeaLevel, kWaterTextureSize, offset(waterFlow.x),
                                        offset(waterFlow.y)};
    bgfx::setUniform(m_state->inverseViewProjection, glm::value_ptr(inverse));
    bgfx::setUniform(m_state->eye, eye.data());
    bgfx::setUniform(m_state->skyPlane, skyPlane.data());
    bgfx::setUniform(m_state->seaPlane, seaPlane.data());
    const std::array<float, 4> fogColour{fog.r, fog.g, fog.b, fog.a};
    const std::array<float, 4> fogAt{fogEdge.x, fogEdge.y, assets::kFogSky, 0.0f};
    bgfx::setUniform(m_state->fog, fogColour.data());
    bgfx::setUniform(m_state->fogEdge, fogAt.data());
    const std::array<float, 4> mistColour{mist.r, mist.g, mist.b, mist.a};
    const std::array<float, 4> mistAt{mistRange.x, mistRange.y, 0.0f, 0.0f};
    bgfx::setUniform(m_state->mist, mistColour.data());
    bgfx::setUniform(m_state->mistRange, mistAt.data());
    const std::array<float, 4> sun{sky.sun.x, sky.sun.y, sky.sun.z, 0.0f};
    const std::array<float, 4> moon{sky.moon.x, sky.moon.y, sky.moon.z, sky.moonLit};
    const std::array<float, 4> moonLight{sky.moonLight.x, sky.moonLight.y, sky.moonLight.z, 0.0f};
    const std::array<float, 4> clouds{sky.cover, sky.cloudSize,
                                      static_cast<float>(std::fmod(seconds, 3600.0)),
                                      static_cast<float>(sky.cloudSeconds)};
    bgfx::setUniform(m_state->sun, sun.data());
    bgfx::setUniform(m_state->moon, moon.data());
    bgfx::setUniform(m_state->moonLight, moonLight.data());
    bgfx::setUniform(m_state->clouds, clouds.data());
    const std::array<float, 12> stars{sky.stars[0].x, sky.stars[0].y, sky.stars[0].z, 0.0f,
                                      sky.stars[1].x, sky.stars[1].y, sky.stars[1].z, 0.0f,
                                      sky.stars[2].x, sky.stars[2].y, sky.stars[2].z, 0.0f};
    bgfx::setUniform(m_state->stars, stars.data(), 3);
    const std::array<float, 4> waves{0.0f, waterSeconds(seconds), sky.wind.x, sky.wind.y};
    bgfx::setUniform(m_state->waterLook, waves.data());
    m_state->waves.update(waterSeconds(seconds), sky.wind);
    const Vec4 look = m_state->waves.look();
    const std::array<float, 4> waveLook{look.x, look.y, look.z, look.w};
    bgfx::setUniform(m_state->wavesUniform, waveLook.data());
    const Vec4 turns = SeaWaves::turns();
    const std::array<float, 4> waveTurns{turns.x, turns.y, turns.z, turns.w};
    bgfx::setUniform(m_state->waveTurnsUniform, waveTurns.data());
    if (const u16 atlas = m_state->waves.texture(); atlas != 0xFFFF) {
        bgfx::setTexture(kWaveStage, m_state->waveSampler, bgfx::TextureHandle{atlas});
    }
    const auto& own = m_state->waterColour;
    const std::array<float, 4> waterColour{own.r, own.g, own.b, 0.0f};
    bgfx::setUniform(m_state->waterColourUniform, waterColour.data());
    bgfx::setTexture(0, m_state->waterSampler, bgfx::TextureHandle{m_state->water.handle()},
                     m_state->water.worldSampler(false, false));
    bgfx::setVertexBuffer(0, m_state->triangle);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_ALWAYS);
    render::submit(kWorldView, m_state->program);
}

u16 OutdoorBackground::waveTexture() const {
    return m_state->waves.texture();
}

Vec4 OutdoorBackground::waveTurns() {
    return SeaWaves::turns();
}

Vec4 OutdoorBackground::waveLook() const {
    return m_state->waves.look();
}

} // namespace mm6r::render
