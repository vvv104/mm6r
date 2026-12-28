#include "mm6r/render/fire_shadows.h"

#include "mm6r/shaders/fireshadow.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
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
// Each side sees a little more than its 90 degrees, kMargin pixels more at
// each edge: a point near where two sides meet lies on the one whose way is
// nearest, and its samples round it then stay in that side's square instead
// of reaching into the next one's (which drew thin dark lines through the
// fire along those meetings).
constexpr float kMargin = 8.0f;
const float kSideAngle = 2.0f * std::atan(1.0f + (2.0f * kMargin / static_cast<float>(FireShadows::kSide)));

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
    // From a side's clip space to its square of the atlas: x and y from
    // -1..1 to the square (rows from the top but in OpenGL), the depth to 0..1.
    const float ySign = caps->originBottomLeft ? 1.0f : -1.0f;
    const float zScale = caps->homogeneousDepth ? 0.5f : 1.0f;
    const float zOffset = caps->homogeneousDepth ? 0.5f : 0.0f;
    const float sideU = 1.0f / static_cast<float>(kFireShadowSides);
    const float sideV = 1.0f / static_cast<float>(kShadowedFires);
    for (std::size_t fire = 0; fire < count; ++fire) {
        const auto& light = lights[fire];
        const float far = fireShadowReach(light.radius);
        const glm::mat4 projection = caps->homogeneousDepth
                                         ? glm::perspectiveRH_NO(kSideAngle, 1.0f, kNear, far)
                                         : glm::perspectiveRH_ZO(kSideAngle, 1.0f, kNear, far);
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
            // The square's place in the atlas: its column and row; in
            // OpenGL the rows count from the bottom.
            const float u0 = static_cast<float>(side) * sideU;
            const float v0 = caps->originBottomLeft ? 1.0f - (static_cast<float>(fire + 1) * sideV)
                                                    : static_cast<float>(fire) * sideV;
            const glm::mat4 toSquare(0.5f * sideU, 0.0f, 0.0f, 0.0f,         //
                                     0.0f, 0.5f * sideV * ySign, 0.0f, 0.0f, //
                                     0.0f, 0.0f, zScale, 0.0f,               //
                                     u0 + (0.5f * sideU), v0 + (0.5f * sideV), zOffset, 1.0f);
            m_state->look.lookup[(fire * kFireShadowSides) + side] = toSquare * projection * eye;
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
