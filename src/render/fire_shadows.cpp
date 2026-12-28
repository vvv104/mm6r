#include "mm6r/render/fire_shadows.h"

#include "mm6r/shaders/fireshadow.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

namespace {

constexpr int kAtlasWidth = FireShadows::kSide * static_cast<int>(kFireShadowSides);
constexpr int kAtlasHeight = FireShadows::kSide * static_cast<int>(kShadowedFires);
// Nearer than this nothing casts (the fire's own flame stands there).
constexpr float kNear = 6.0f;
// The pixels more each side sees at each edge (fireShadowSideAngle).
constexpr float kMargin = 8.0f;
// How far a side sees: 1 over the tangent of half its angle.
constexpr float kFocal = 1.0f / (1.0f + (2.0f * kMargin / static_cast<float>(FireShadows::kSide)));

// The finest depth format the GPU can draw into and sample.
bgfx::TextureFormat::Enum depthFormat() {
    const auto* caps = bgfx::getCaps();
    constexpr u16 kNeeds = BGFX_CAPS_FORMAT_TEXTURE_2D | BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER;
    for (const auto format :
         {bgfx::TextureFormat::D32F, bgfx::TextureFormat::D24, bgfx::TextureFormat::D16}) {
        if ((caps->formats[format] & kNeeds) == kNeeds) {
            return format;
        }
    }
    return bgfx::TextureFormat::Count;
}

// Each side's way and its up: +x, -x, +y, -y, +z, -z.
struct Side {
    Vec3 forward;
    Vec3 up;
};
constexpr std::array<Side, kFireShadowSides> kSides{{
    {.forward = {1.0f, 0.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {-1.0f, 0.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {0.0f, 1.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {0.0f, -1.0f, 0.0f}, .up = {0.0f, 0.0f, 1.0f}},
    {.forward = {0.0f, 0.0f, 1.0f}, .up = {1.0f, 0.0f, 0.0f}},
    {.forward = {0.0f, 0.0f, -1.0f}, .up = {1.0f, 0.0f, 0.0f}},
}};

} // namespace

float fireShadowSideAngle() {
    return 2.0f * std::atan(1.0f / kFocal);
}

FireShadowPlace fireShadowPlace(std::size_t fire, Vec3 seen, bool fromBottom) {
    const Vec3 size = glm::abs(seen);
    std::size_t side = 0;
    if (size.x >= size.y && size.x >= size.z) {
        side = seen.x >= 0.0f ? 0 : 1;
    } else if (size.y >= size.z) {
        side = seen.y >= 0.0f ? 2 : 3;
    } else {
        side = seen.z >= 0.0f ? 4 : 5;
    }
    // The point across, up and along the side's way, as its view (the way
    // and the up of kSides) sees it.
    constexpr std::array<std::array<float, 9>, kFireShadowSides> kAxes{{
        {0, -1, 0, 0, 0, 1, 1, 0, 0},
        {0, 1, 0, 0, 0, 1, -1, 0, 0},
        {1, 0, 0, 0, 0, 1, 0, 1, 0},
        {-1, 0, 0, 0, 0, 1, 0, -1, 0},
        {0, 1, 0, 1, 0, 0, 0, 0, 1},
        {0, -1, 0, 1, 0, 0, 0, 0, -1},
    }};
    const auto& axes = kAxes[side];
    const float across = (axes[0] * seen.x) + (axes[1] * seen.y) + (axes[2] * seen.z);
    const float up = (axes[3] * seen.x) + (axes[4] * seen.y) + (axes[5] * seen.z);
    const float along = (axes[6] * seen.x) + (axes[7] * seen.y) + (axes[8] * seen.z);
    const float row = fromBottom ? static_cast<float>(kShadowedFires - 1 - fire) : static_cast<float>(fire);
    const float flip = fromBottom ? 1.0f : -1.0f;
    return {.side = side,
            .at = {(static_cast<float>(side) + 0.5f + (0.5f * kFocal * across / along)) /
                       static_cast<float>(kFireShadowSides),
                   (row + 0.5f + (0.5f * flip * kFocal * up / along)) / static_cast<float>(kShadowedFires)}};
}

struct FireShadows::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle at = BGFX_INVALID_HANDLE; // u_fireShadowAt
    bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle frame = BGFX_INVALID_HANDLE;
    std::vector<assets::FireLight> lights;
    FireShadowLook look;
};

FireShadows::FireShadows(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<FireShadows>> FireShadows::create() {
    if ((bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_COMPARE_LEQUAL) == 0) {
        return core::makeError("the GPU cannot compare depths in a shader", "fire shadows");
    }
    const auto format = depthFormat();
    if (format == bgfx::TextureFormat::Count) {
        return core::makeError("no depth format to draw into and sample", "fire shadows");
    }
    auto program = loadProgram(shaders::kShader_vs_fireshadow, shaders::kShader_fs_fireshadow);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->at = bgfx::createUniform("u_fireShadowAt", bgfx::UniformType::Vec4);
    constexpr u64 kFlags = BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL | BGFX_SAMPLER_U_CLAMP |
                           BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP;
    state->texture = bgfx::createTexture2D(kAtlasWidth, kAtlasHeight, false, 1, format, kFlags);
    state->frame = bgfx::createFrameBuffer(1, &state->texture, false);
    state->look.texture = state->texture.idx;
    state->look.texelShare = 1.0f / static_cast<float>(kAtlasWidth);
    state->look.focal = kFocal;
    state->look.fromBottom = bgfx::getCaps()->originBottomLeft;
    return std::unique_ptr<FireShadows>(new FireShadows(std::move(state)));
}

FireShadows::~FireShadows() {
    bgfx::destroy(m_state->frame);
    bgfx::destroy(m_state->texture);
    bgfx::destroy(m_state->at);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->program);
}

void FireShadows::begin(std::span<const assets::FireLight> lights) {
    const auto* caps = bgfx::getCaps();
    const std::size_t count = std::min(lights.size(), kShadowedFires);
    m_state->lights.assign(lights.begin(), lights.begin() + static_cast<std::ptrdiff_t>(count));
    m_state->look.count = count;
    const float angle = fireShadowSideAngle();
    for (std::size_t fire = 0; fire < count; ++fire) {
        const auto& light = lights[fire];
        const float far = fireShadowReach(light.radius);
        const glm::mat4 projection = caps->homogeneousDepth ? glm::perspectiveRH_NO(angle, 1.0f, kNear, far)
                                                            : glm::perspectiveRH_ZO(angle, 1.0f, kNear, far);
        for (std::size_t side = 0; side < kFireShadowSides; ++side) {
            const auto view =
                static_cast<bgfx::ViewId>(kFirstFireShadowView + (fire * kFireShadowSides) + side);
            const glm::mat4 eye =
                glm::lookAtRH(light.position, light.position + kSides[side].forward, kSides[side].up);
            const auto x = static_cast<u16>(static_cast<int>(side) * kSide);
            const auto y = static_cast<u16>(static_cast<int>(fire) * kSide);
            bgfx::setViewName(view, "fire shadow");
            bgfx::setViewFrameBuffer(view, m_state->frame);
            bgfx::setViewRect(view, x, y, kSide, kSide);
            bgfx::setViewClear(view, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
            bgfx::setViewTransform(view, glm::value_ptr(eye), glm::value_ptr(projection));
            bgfx::touch(view);
        }
    }
}

std::size_t FireShadows::count() const {
    return m_state->look.count;
}

const assets::FireLight& FireShadows::light(std::size_t fire) const {
    return m_state->lights[fire];
}

void FireShadows::submit(std::size_t fire, std::size_t side, u16 texture) const {
    const auto& light = m_state->lights[fire];
    const std::array<float, 4> at{light.position.x, light.position.y, light.position.z,
                                  fireShadowReach(light.radius)};
    bgfx::setUniform(m_state->at, at.data());
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture});
    bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    render::submit(static_cast<bgfx::ViewId>(kFirstFireShadowView + (fire * kFireShadowSides) + side),
                   m_state->program);
}

FireShadowLook FireShadows::look() const {
    return m_state->look;
}

} // namespace mm6r::render
