#include "mm6r/render/indoor_scene.h"

#include "mm6r/render/portal_visibility.h"
#include "mm6r/render/texture.h"
#include "mm6r/shaders/world.h"

#include <bgfx/bgfx.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"
#include "world_lighting.h"

namespace mm6r::render {

namespace {

constexpr std::array<float, 4> kWhite{1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::array<float, 4> kWireColor{0.2f, 1.0f, 0.3f, 1.0f};
constexpr std::array<float, 4> kPortalColor{1.0f, 0.3f, 0.9f, 1.0f};
constexpr std::array<float, 4> kInvisibleColor{1.0f, 0.1f, 0.1f, 0.4f};
// The first of the three samplers of the texture held at its edges (fs_world.sc).
constexpr u8 kHeldStage = 8;
constexpr u8 kBottomStage = 12; // s_bottom: still water's bottom

struct GpuBatch {
    // Dynamic: moving faces (doors) update the vertices in place.
    bgfx::DynamicVertexBufferHandle vertices = BGFX_INVALID_HANDLE;
    std::size_t source = 0; // the batch of the mesh it was made from
    std::size_t vertexCount = 0;
    bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle lines = BGFX_INVALID_HANDLE;
    std::vector<Texture> textures;  // one per animation frame, or the still texture
    std::vector<std::string> names; // of the textures
    bool colorKey = false;
    std::vector<data::TextureFrame> animation;
    std::vector<assets::SectorRange> sectors;
    std::size_t triangles = 0;
    bool water = false;
    bool terrain = false;
    Texture bottom; // still water's bottom (assets::MeshBatch::bottom); none: invalid
};

Texture loadBatchTexture(const IndoorScene::TextureLoader& loadTexture, std::string_view name,
                         bool colorKey) {
    const auto levels = loadTexture(name, colorKey);
    if (levels.empty()) {
        return {};
    }
    return {levels, Texture::Filter::Linear, Texture::Wrap::Repeat};
}

bgfx::IndexBufferHandle indexBuffer(const std::vector<u32>& indices) {
    return bgfx::createIndexBuffer(bgfx::copy(indices.data(), static_cast<u32>(indices.size() * sizeof(u32))),
                                   BGFX_BUFFER_INDEX32);
}

} // namespace

struct IndoorScene::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle held = BGFX_INVALID_HANDLE;  // held at the edges both ways
    bgfx::UniformHandle heldU = BGFX_INVALID_HANDLE; // across u alone
    bgfx::UniformHandle heldV = BGFX_INVALID_HANDLE; // across v alone
    bgfx::UniformHandle color = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle uvOffset = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle bottom = BGFX_INVALID_HANDLE;
    LightingUniforms lighting;
    Texture white; // for lines
    std::vector<GpuBatch> batches;
    bgfx::VertexBufferHandle portals = BGFX_INVALID_HANDLE;
    u32 portalVertices = 0;
    bgfx::VertexBufferHandle invisible = BGFX_INVALID_HANDLE;
    u32 invisibleVertices = 0;
    std::size_t drawnCalls = 0;
    std::size_t drawnTriangles = 0;
    // The faces within each fire's reach (reachFires): for each set, the
    // batches it has faces of and their triangles' indices.
    struct Reach {
        std::size_t batch = 0;
        bgfx::IndexBufferHandle indices = BGFX_INVALID_HANDLE;
    };
    std::vector<std::vector<Reach>> reach;
    bool reached = false;
};

IndoorScene::IndoorScene(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<IndoorScene>> IndoorScene::create(const assets::WorldMesh& mesh,
                                                               const TextureLoader& loadTexture) {
    auto program = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world);
    if (!program) {
        return program.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->held = bgfx::createUniform("s_textureHeld", bgfx::UniformType::Sampler);
    state->heldU = bgfx::createUniform("s_textureHeldU", bgfx::UniformType::Sampler);
    state->heldV = bgfx::createUniform("s_textureHeldV", bgfx::UniformType::Sampler);
    state->color = bgfx::createUniform("u_color", bgfx::UniformType::Vec4);
    state->uvOffset = bgfx::createUniform("u_uvOffset", bgfx::UniformType::Vec4);
    state->bottom = bgfx::createUniform("s_bottom", bgfx::UniformType::Sampler);
    core::Image white(1, 1);
    white.at(0, 0) = core::Rgba8{.r = 255, .g = 255, .b = 255, .a = 255};
    state->white = Texture(white, Texture::Filter::Point);

    makeBatches(*state, mesh, loadTexture);
    return std::unique_ptr<IndoorScene>(new IndoorScene(std::move(state)));
}

void IndoorScene::makeBatches(State& state, const assets::WorldMesh& mesh, const TextureLoader& loadTexture) {
    // The textures of the mesh before.
    std::multimap<std::pair<std::string, bool>, Texture> kept;
    for (auto& batch : state.batches) {
        for (std::size_t i = 0; i < batch.textures.size() && i < batch.names.size(); ++i) {
            kept.emplace(std::pair(batch.names[i], batch.colorKey), std::move(batch.textures[i]));
        }
    }
    destroyBatches(state);
    bgfx::VertexLayout layout;
    layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord1, 1, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
        .end();
    static_assert(sizeof(assets::WorldVertex) == 14 * sizeof(float));

    for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
        const auto& batch = mesh.batches[b];
        if (batch.indices.empty()) {
            continue;
        }
        GpuBatch gpu;
        gpu.source = b;
        gpu.vertexCount = batch.vertices.size();
        gpu.colorKey = batch.colorKey;
        if (batch.animation.empty()) {
            gpu.names.push_back(batch.texture);
        } else {
            for (const auto& frame : batch.animation) {
                gpu.names.push_back(frame.texture);
            }
            gpu.animation = batch.animation;
        }
        for (const auto& name : gpu.names) {
            const auto had = kept.find(std::pair(name, batch.colorKey));
            if (had != kept.end()) {
                gpu.textures.push_back(std::move(had->second));
                kept.erase(had);
            } else {
                gpu.textures.push_back(loadBatchTexture(loadTexture, name, batch.colorKey));
            }
        }
        if (!std::ranges::all_of(gpu.textures, &Texture::valid)) {
            continue;
        }
        gpu.vertices = bgfx::createDynamicVertexBuffer(
            bgfx::copy(batch.vertices.data(),
                       static_cast<u32>(batch.vertices.size() * sizeof(assets::WorldVertex))),
            layout);
        gpu.indices = indexBuffer(batch.indices);
        gpu.lines = indexBuffer(batch.lines);
        gpu.sectors = batch.sectors;
        gpu.water = batch.water;
        gpu.terrain = batch.terrain;
        if (!batch.bottom.empty()) {
            gpu.bottom = loadBatchTexture(loadTexture, batch.bottom, false);
        }
        gpu.triangles = batch.indices.size() / 3;
        state.batches.push_back(std::move(gpu));
    }

    // Untextured points, for the debug overlays.
    const auto pointBuffer = [&layout](const std::vector<Vec3>& positions) {
        std::vector<assets::WorldVertex> points;
        points.reserve(positions.size());
        for (const Vec3& p : positions) {
            points.push_back({.x = p.x, .y = p.y, .z = p.z, .u = 0.0f, .v = 0.0f, .darkness = 0.0f});
        }
        return bgfx::createVertexBuffer(
            bgfx::copy(points.data(), static_cast<u32>(points.size() * sizeof(assets::WorldVertex))), layout);
    };
    if (!mesh.portalLines.empty()) {
        state.portals = pointBuffer(mesh.portalLines);
        state.portalVertices = static_cast<u32>(mesh.portalLines.size());
    }
    if (!mesh.invisibleTriangles.empty()) {
        state.invisible = pointBuffer(mesh.invisibleTriangles);
        state.invisibleVertices = static_cast<u32>(mesh.invisibleTriangles.size());
    }
}

void IndoorScene::destroyBatches(State& state) {
    for (const auto& set : state.reach) {
        for (const auto& part : set) {
            bgfx::destroy(part.indices);
        }
    }
    state.reach.clear();
    state.reached = false;
    for (auto& batch : state.batches) {
        bgfx::destroy(batch.vertices);
        bgfx::destroy(batch.indices);
        bgfx::destroy(batch.lines);
    }
    state.batches.clear();
    if (bgfx::isValid(state.portals)) {
        bgfx::destroy(state.portals);
        state.portals = BGFX_INVALID_HANDLE;
    }
    state.portalVertices = 0;
    if (bgfx::isValid(state.invisible)) {
        bgfx::destroy(state.invisible);
        state.invisible = BGFX_INVALID_HANDLE;
    }
    state.invisibleVertices = 0;
}

void IndoorScene::remake(const assets::WorldMesh& mesh, const TextureLoader& loadTexture) {
    makeBatches(*m_state, mesh, loadTexture);
}

void IndoorScene::updateVertices(const assets::WorldMesh& mesh, std::span<const std::size_t> batches) {
    for (const auto& gpu : m_state->batches) {
        if (gpu.source >= mesh.batches.size() || std::ranges::find(batches, gpu.source) == batches.end()) {
            continue;
        }
        const auto& vertices = mesh.batches[gpu.source].vertices;
        if (vertices.size() != gpu.vertexCount) {
            continue;
        }
        bgfx::update(
            gpu.vertices, 0,
            bgfx::copy(vertices.data(), static_cast<u32>(vertices.size() * sizeof(assets::WorldVertex))));
    }
}

IndoorScene::~IndoorScene() {
    destroyBatches(*m_state);
    bgfx::destroy(m_state->bottom);
    bgfx::destroy(m_state->uvOffset);
    bgfx::destroy(m_state->color);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->held);
    bgfx::destroy(m_state->heldU);
    bgfx::destroy(m_state->heldV);
    bgfx::destroy(m_state->program);
}

void IndoorScene::draw(const Camera& camera, IVec2 viewport, const IndoorDrawOptions& options) {
    m_state->drawnCalls = 0;
    m_state->drawnTriangles = 0;
    if (viewport.x <= 0 || viewport.y <= 0) {
        return;
    }
    const float aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    const glm::mat4 view = camera.view();
    const glm::mat4 projection = camera.projection(aspect, bgfx::getCaps()->homogeneousDepth);
    const bgfx::ViewId into = options.reflection ? kReflectionView : kWorldView;
    bgfx::setViewTransform(into, glm::value_ptr(view), glm::value_ptr(projection));
    if (!options.reflection) {
        for (const bgfx::ViewId after :
             {kWorldSpriteView, kWorldFlameView, kWorldSmokeView, kWorldBallView}) {
            bgfx::setViewTransform(after, glm::value_ptr(view), glm::value_ptr(projection));
        }
    }

    // Face winding is not settled yet, so no side is culled here; indoors the
    // shader leaves out a face seen from behind its plane
    // (IndoorLighting::frontOnly). Batches come in layer order and a later
    // one wins at equal depth (shores over water).
    constexpr u64 kFaces = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z |
                           BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA;
    constexpr u64 kLines =
        BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_PT_LINES;
    const std::vector<bool> every;
    const std::vector<bool>& sectors = options.sectors != nullptr ? *options.sectors : every;

    // Flowing water: the offset wraps at whole textures.
    const auto flow = [&options](float speed) {
        return static_cast<float>(std::fmod(static_cast<double>(speed) * options.seconds, 1.0));
    };
    // Fraction of its distance terrain is pushed back (24-bit depth resolves
    // about 1e-4 of the distance at the far plane).
    constexpr float kTerrainPush = 0.001f;
    const std::array<float, 4> waterOffset{flow(options.waterFlow.x), flow(options.waterFlow.y), 0.0f, 0.0f};
    constexpr std::array<float, 4> kNoOffset{};

    const auto submit = [this, &options, into](u64 state, const std::array<float, 4>& color,
                                               const Texture& texture, const std::array<float, 4>& uvOffset,
                                               bool water = false, bool terrain = false) {
        // Faces are lit; lines are drawn as they are.
        m_state->lighting.set(state == kFaces ? options.lighting
                                              : IndoorLighting{.enabled = false, .lights = {}},
                              water && state == kFaces, terrain && state == kFaces);
        const bgfx::TextureHandle handle{texture.handle()};
        bgfx::setTexture(0, m_state->sampler, handle, texture.worldSampler(false, false));
        // The same texture held at its edges, for the faces within one copy of it.
        bgfx::setTexture(kHeldStage, m_state->held, handle, texture.worldSampler(true, true));
        bgfx::setTexture(kHeldStage + 1, m_state->heldU, handle, texture.worldSampler(true, false));
        bgfx::setTexture(kHeldStage + 2, m_state->heldV, handle, texture.worldSampler(false, true));
        bgfx::setUniform(m_state->color, color.data());
        bgfx::setUniform(m_state->uvOffset, uvOffset.data());
        bgfx::setState(state);
        render::submit(into, m_state->program);
        ++m_state->drawnCalls;
    };

    for (const auto& batch : m_state->batches) {
        // The water does not mirror itself.
        if (options.reflection && batch.water) {
            continue;
        }
        std::array<float, 4> uvOffset = batch.water ? waterOffset : kNoOffset;
        uvOffset[2] = batch.terrain ? kTerrainPush : 0.0f;
        // Still water with a bottom of its pool's stone (w 1).
        if (batch.bottom.valid()) {
            uvOffset[3] = 1.0f;
        }
        if (options.textured) {
            const Texture& texture =
                batch.textures[assets::animationFrameAt(batch.animation, options.seconds)];
            for (const auto& run : visibleRuns(batch.sectors, sectors, false)) {
                bgfx::setVertexBuffer(0, batch.vertices);
                bgfx::setIndexBuffer(batch.indices, run.first, run.count);
                if (batch.bottom.valid()) {
                    bgfx::setTexture(kBottomStage, m_state->bottom,
                                     bgfx::TextureHandle{batch.bottom.handle()});
                }
                submit(kFaces, kWhite, texture, uvOffset, batch.water, batch.terrain);
                m_state->drawnTriangles += run.count / 3;
            }
        }
        if (options.wireframe) {
            for (const auto& run : visibleRuns(batch.sectors, sectors, true)) {
                bgfx::setVertexBuffer(0, batch.vertices);
                bgfx::setIndexBuffer(batch.lines, run.first, run.count);
                submit(kLines, kWireColor, m_state->white, uvOffset);
            }
        }
    }
    if (options.invisible && m_state->invisibleVertices > 0) {
        bgfx::setVertexBuffer(0, m_state->invisible, 0, m_state->invisibleVertices);
        submit(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_ALPHA, kInvisibleColor,
               m_state->white, kNoOffset);
    }
    if (options.portals && m_state->portalVertices > 0) {
        bgfx::setVertexBuffer(0, m_state->portals, 0, m_state->portalVertices);
        submit((kLines & ~BGFX_STATE_DEPTH_TEST_MASK) | BGFX_STATE_DEPTH_TEST_ALWAYS, kPortalColor,
               m_state->white, kNoOffset);
    }
}

void IndoorScene::drawShadows(const ShadowMap& shadows, double seconds) const {
    for (const auto& batch : m_state->batches) {
        // The sea and the rivers lie flat at the bottom: nothing below to shade.
        if (batch.water) {
            continue;
        }
        const Texture& texture = batch.textures[assets::animationFrameAt(batch.animation, seconds)];
        for (std::size_t cascade = 0; cascade < kShadowCascades; ++cascade) {
            bgfx::setVertexBuffer(0, batch.vertices);
            bgfx::setIndexBuffer(batch.indices);
            shadows.submit(cascade, texture.handle());
        }
    }
}

void IndoorScene::drawFireShadows(const FireShadows& shadows, double seconds,
                                  std::span<const std::vector<bool>> near) const {
    for (const auto& batch : m_state->batches) {
        if (batch.water) {
            continue;
        }
        const Texture& texture = batch.textures[assets::animationFrameAt(batch.animation, seconds)];
        for (std::size_t fire = 0; fire < std::min(shadows.count(), near.size()); ++fire) {
            const auto runs = visibleRuns(batch.sectors, near[fire], false);
            for (std::size_t side = 0; side < kFireShadowSides; ++side) {
                for (const auto& run : runs) {
                    bgfx::setVertexBuffer(0, batch.vertices);
                    bgfx::setIndexBuffer(batch.indices, run.first, run.count);
                    shadows.submit(fire, side, texture.handle());
                }
            }
        }
    }
}

void IndoorScene::reachFires(const assets::WorldMesh& mesh, std::span<const Vec4> spheres) {
    auto& state = *m_state;
    for (const auto& set : state.reach) {
        for (const auto& part : set) {
            bgfx::destroy(part.indices);
        }
    }
    state.reach.assign(spheres.size(), {});
    for (std::size_t s = 0; s < spheres.size(); ++s) {
        const Vec3 centre(spheres[s]);
        const float radius = spheres[s].w;
        if (radius <= 0.0f) {
            continue;
        }
        for (std::size_t b = 0; b < state.batches.size(); ++b) {
            const auto& gpu = state.batches[b];
            if (gpu.water || gpu.source >= mesh.batches.size()) {
                continue;
            }
            const auto& batch = mesh.batches[gpu.source];
            std::vector<u32> indices;
            for (std::size_t t = 0; t + 2 < batch.indices.size(); t += 3) {
                Vec3 low(std::numeric_limits<float>::max());
                Vec3 high(std::numeric_limits<float>::lowest());
                for (std::size_t k = 0; k < 3; ++k) {
                    const auto& v = batch.vertices[batch.indices[t + k]];
                    low = glm::min(low, Vec3(v.x, v.y, v.z));
                    high = glm::max(high, Vec3(v.x, v.y, v.z));
                }
                if (glm::length(glm::clamp(centre, low, high) - centre) <= radius) {
                    indices.insert(indices.end(), batch.indices.begin() + static_cast<std::ptrdiff_t>(t),
                                   batch.indices.begin() + static_cast<std::ptrdiff_t>(t + 3));
                }
            }
            if (!indices.empty()) {
                const auto* memory =
                    bgfx::copy(indices.data(), static_cast<u32>(indices.size() * sizeof(u32)));
                state.reach[s].push_back(
                    {.batch = b, .indices = bgfx::createIndexBuffer(memory, BGFX_BUFFER_INDEX32)});
            }
        }
    }
    state.reached = true;
}

bool IndoorScene::reachesFires() const {
    return m_state->reached;
}

void IndoorScene::drawFireReach(const FireShadows& shadows, double seconds,
                                std::span<const std::size_t> reach) const {
    const auto& state = *m_state;
    for (std::size_t fire = 0; fire < std::min(shadows.count(), reach.size()); ++fire) {
        if (reach[fire] >= state.reach.size()) {
            continue;
        }
        for (const auto& part : state.reach[reach[fire]]) {
            const auto& batch = state.batches[part.batch];
            const Texture& texture = batch.textures[assets::animationFrameAt(batch.animation, seconds)];
            for (std::size_t side = 0; side < kFireShadowSides; ++side) {
                bgfx::setVertexBuffer(0, batch.vertices);
                bgfx::setIndexBuffer(part.indices);
                shadows.submit(fire, side, texture.handle());
            }
        }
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

std::size_t IndoorScene::drawnCalls() const {
    return m_state->drawnCalls;
}

std::size_t IndoorScene::drawnTriangles() const {
    return m_state->drawnTriangles;
}

} // namespace mm6r::render
