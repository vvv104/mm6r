#include "mm6r/render/shadow_map.h"

#include "mm6r/shaders/shadow.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>

#include <array>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

namespace {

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

} // namespace

struct ShadowMap::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    std::array<bgfx::TextureHandle, kShadowCascades> textures{};
    std::array<bgfx::FrameBufferHandle, kShadowCascades> frames{};
    ShadowLook look;
};

ShadowMap::ShadowMap(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<ShadowMap>> ShadowMap::create() {
    if ((bgfx::getCaps()->supported & BGFX_CAPS_TEXTURE_COMPARE_LEQUAL) == 0) {
        return core::makeError("the GPU cannot compare depths in a shader", "shadows");
    }
    const auto format = depthFormat();
    if (format == bgfx::TextureFormat::Count) {
        return core::makeError("no depth format to draw into and sample", "shadows");
    }
    auto program = loadProgram(shaders::kShader_vs_shadow, shaders::kShader_fs_shadow);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    constexpr u64 kFlags = BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL | BGFX_SAMPLER_U_CLAMP |
                           BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_W_CLAMP;
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        state->textures[i] = bgfx::createTexture2D(kResolution, kResolution, false, 1, format, kFlags);
        state->frames[i] = bgfx::createFrameBuffer(1, &state->textures[i], false);
        state->look.textures[i] = state->textures[i].idx;
    }
    state->look.texelShare = 1.0f / static_cast<float>(kResolution);
    return std::unique_ptr<ShadowMap>(new ShadowMap(std::move(state)));
}

ShadowMap::~ShadowMap() {
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        bgfx::destroy(m_state->frames[i]);
        bgfx::destroy(m_state->textures[i]);
    }
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->program);
}

bool ShadowMap::homogeneousDepth() {
    return bgfx::getCaps()->homogeneousDepth;
}

void ShadowMap::begin(const std::array<ShadowCascade, kShadowCascades>& cascades) {
    const auto* caps = bgfx::getCaps();
    // From the light's clip space to the texture: x and y from -1..1 to
    // 0..1 (rows from the top but in OpenGL), the depth to 0..1.
    const float ySign = caps->originBottomLeft ? 0.5f : -0.5f;
    const float zScale = caps->homogeneousDepth ? 0.5f : 1.0f;
    const float zOffset = caps->homogeneousDepth ? 0.5f : 0.0f;
    const glm::mat4 toTexture(0.5f, 0.0f, 0.0f, 0.0f,   //
                              0.0f, ySign, 0.0f, 0.0f,  //
                              0.0f, 0.0f, zScale, 0.0f, //
                              0.5f, 0.5f, zOffset, 1.0f);
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        const auto view = static_cast<bgfx::ViewId>(kFirstShadowView + i);
        bgfx::setViewName(view, "shadow");
        bgfx::setViewFrameBuffer(view, m_state->frames[i]);
        bgfx::setViewRect(view, 0, 0, kResolution, kResolution);
        bgfx::setViewClear(view, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
        bgfx::setViewTransform(view, glm::value_ptr(cascades[i].view),
                               glm::value_ptr(cascades[i].projection));
        bgfx::touch(view);
        m_state->look.lookup[i] = toTexture * cascades[i].projection * cascades[i].view;
        m_state->look.texel[i] = cascades[i].texel;
    }
    m_state->look.on = true;
}

void ShadowMap::submit(std::size_t cascade, u16 texture) const {
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture});
    bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    render::submit(static_cast<bgfx::ViewId>(kFirstShadowView + cascade), m_state->program);
}

ShadowLook ShadowMap::look() const {
    return m_state->look;
}

} // namespace mm6r::render
