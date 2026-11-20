#include "mm6r/render/indoor_scene.h"

#include "mm6r/render/texture.h"
#include "mm6r/shaders/world.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>

#include "shader_program.h"

namespace mm6r::render {

namespace {

constexpr bgfx::ViewId kWorldView = 0;

struct GpuBatch {
    bgfx::VertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    Texture texture;
    std::size_t triangles = 0;
};

} // namespace

struct IndoorScene::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    std::vector<GpuBatch> batches;
};

IndoorScene::IndoorScene(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<IndoorScene>> IndoorScene::create(const assets::IndoorMesh& mesh,
                                                               const TextureLoader& loadTexture) {
    auto program = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);

    bgfx::VertexLayout layout;
    layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();
    static_assert(sizeof(assets::WorldVertex) == 5 * sizeof(float));

    for (const auto& batch : mesh.batches) {
        const auto levels = loadTexture(batch.texture);
        if (levels.empty() || batch.indices.empty()) {
            continue;
        }
        GpuBatch gpu;
        gpu.texture = Texture(levels, Texture::Filter::Point, Texture::Wrap::Repeat);
        gpu.vertices = bgfx::createVertexBuffer(
            bgfx::copy(batch.vertices.data(),
                       static_cast<u32>(batch.vertices.size() * sizeof(assets::WorldVertex))),
            layout);
        gpu.indices = bgfx::createIndexBuffer(
            bgfx::copy(batch.indices.data(), static_cast<u32>(batch.indices.size() * sizeof(u32))),
            BGFX_BUFFER_INDEX32);
        gpu.triangles = batch.indices.size() / 3;
        state->batches.push_back(std::move(gpu));
    }
    return std::unique_ptr<IndoorScene>(new IndoorScene(std::move(state)));
}

IndoorScene::~IndoorScene() {
    for (auto& batch : m_state->batches) {
        bgfx::destroy(batch.vertices);
        bgfx::destroy(batch.indices);
    }
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->program);
}

void IndoorScene::draw(const Camera& camera, IVec2 viewport) const {
    if (viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    const glm::mat4 view = camera.view();
    const glm::mat4 projection = camera.projection(aspect, bgfx::getCaps()->homogeneousDepth);
    bgfx::setViewTransform(kWorldView, glm::value_ptr(view), glm::value_ptr(projection));

    // Face winding is not settled yet, so both sides are drawn.
    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z |
                           BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA;
    for (const auto& batch : m_state->batches) {
        bgfx::setVertexBuffer(0, batch.vertices);
        bgfx::setIndexBuffer(batch.indices);
        bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{batch.texture.handle()});
        bgfx::setState(kState);
        bgfx::submit(kWorldView, m_state->program);
    }
}

std::size_t IndoorScene::batchCount() const {
    return m_state->batches.size();
}

std::size_t IndoorScene::triangleCount() const {
    std::size_t total = 0;
    for (const auto& batch : m_state->batches) {
        total += batch.triangles;
    }
    return total;
}

} // namespace mm6r::render
