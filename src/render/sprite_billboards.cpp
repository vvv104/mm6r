#include "mm6r/render/sprite_billboards.h"

#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/render/texture.h"
#include "mm6r/shaders/outline.h"
#include "mm6r/shaders/world.h"

#include <bgfx/bgfx.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"
#include "world_lighting.h"

namespace mm6r::render {

namespace {

constexpr std::array<float, 4> kWhite{1.0f, 1.0f, 1.0f, 1.0f};

// As assets::WorldVertex; no plane nor sector: every light near lights it.
struct Vertex {
    float x, y, z, u, v, darkness;
    float nx = 0.0f, ny = 0.0f, nz = 0.0f, sector = 0.0f;
    float uMin = 1.0f, vMin = 1.0f, uMax = 0.0f, vMax = 0.0f; // not kept to (WorldVertex)
};

} // namespace

std::optional<BillboardHit> rayBillboard(Vec3 left, Vec3 right, float width, float height, Vec3 eye,
                                         Vec3 direction) noexcept {
    // The billboard's plane: through `left`, upright, along `right`.
    const Vec3 normal(-right.y, right.x, 0.0f);
    const float facing = glm::dot(direction, normal);
    if (std::abs(facing) < 1e-6f || width <= 0.0f || height <= 0.0f) {
        return std::nullopt;
    }
    const float distance = glm::dot(left - eye, normal) / facing;
    if (distance <= 0.0f) {
        return std::nullopt;
    }
    const Vec3 at = eye + (direction * distance) - left;
    const float u = glm::dot(at, right) / width;
    const float v = 1.0f - (at.z / height);
    if (u < 0.0f || u >= 1.0f || v < 0.0f || v >= 1.0f) {
        return std::nullopt;
    }
    return BillboardHit{.distance = distance, .uv = {u, v}};
}

Vec2 outlineStep(Vec2 size, float depth, float fieldOfView, float viewHeight, float pixels) noexcept {
    if (size.x <= 0.0f || size.y <= 0.0f || viewHeight <= 0.0f) {
        return Vec2(0.0f);
    }
    // A pixel's side in map units that far off.
    const float pixel = 2.0f * depth * std::tan(fieldOfView / 2.0f) / viewHeight;
    return Vec2(pixel * pixels) / size;
}

struct SpriteBillboards::State {
    SpriteLoader loadSprite;
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle outline = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle outlineStep = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout outlineLayout;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle color = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle uvOffset = BGFX_INVALID_HANDLE;
    LightingUniforms lighting;
    bgfx::IndexBufferHandle quad = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
    // A sprite's picture: on the GPU, and which of its pixels show (for picking).
    struct Picture {
        Texture texture;
        IVec2 size{0};                   // of its image
        Vec2 drawn{0.0f};                // in the original's pixels
        std::vector<std::uint8_t> shows; // row by row, 1 where the pixel shows
        bool fallingWater = false;
    };
    std::unordered_map<std::string, Picture> pictures; // by "<sprite>#<palette>"; invalid: cannot load
    std::size_t drawn = 0;
    // The billboards of the last draw, for picking.
    struct Drawn {
        std::size_t sprite = 0;
        Vec3 left{0.0f};
        Vec3 right{0.0f};
        float width = 0.0f;
        float height = 0.0f;
        bool mirrored = false;
        bool mark = false; // not pointed at
        const Picture* picture = nullptr;
    };
    std::vector<Drawn> last;

    const Picture& picture(const std::string& sprite, int paletteId) {
        auto [it, fresh] = pictures.try_emplace(std::format("{}#{}", sprite, paletteId));
        if (fresh) {
            const auto loaded = loadSprite(sprite, paletteId);
            const core::Image& image = loaded.image;
            if (!image.empty()) {
                // A larger picture of the art pack gets its mip levels: drawn
                // at the original's size it would shimmer from afar.
                it->second.texture =
                    loaded.size.x > 0
                        ? Texture(std::span(&image, 1), Texture::Filter::Linear, Texture::Wrap::Clamp)
                        : Texture(image, Texture::Filter::Linear);
                it->second.size = IVec2(static_cast<int>(image.width()), static_cast<int>(image.height()));
                it->second.drawn = Vec2(loaded.size.x > 0 ? loaded.size : it->second.size);
                it->second.fallingWater = loaded.fallingWater;
                // One byte a pixel, filled at once (a vector<bool> pushed bit by bit
                // took a third of a second for a tree in a debug build).
                const auto& pixels = image.pixels();
                it->second.shows.resize(pixels.size());
                std::ranges::transform(pixels, it->second.shows.begin(),
                                       [](const core::Rgba8& pixel) { return pixel.a != 0 ? 1 : 0; });
            }
        }
        return it->second;
    }
};

SpriteBillboards::SpriteBillboards(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<SpriteBillboards>> SpriteBillboards::create(SpriteLoader loadSprite) {
    auto program = loadProgram(shaders::kShader_vs_world, shaders::kShader_fs_world);
    if (!program) {
        return program.error();
    }
    auto outline = loadProgram(shaders::kShader_vs_outline, shaders::kShader_fs_outline);
    if (!outline) {
        bgfx::destroy(program.value());
        return outline.error();
    }
    auto state = std::make_unique<State>();
    state->loadSprite = std::move(loadSprite);
    state->program = program.value();
    state->outline = outline.value();
    state->outlineStep = bgfx::createUniform("u_step", bgfx::UniformType::Vec4);
    state->outlineLayout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .end();
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->color = bgfx::createUniform("u_color", bgfx::UniformType::Vec4);
    state->uvOffset = bgfx::createUniform("u_uvOffset", bgfx::UniformType::Vec4);
    static constexpr std::array<u16, 6> kQuad{0, 1, 2, 0, 2, 3};
    state->quad = bgfx::createIndexBuffer(bgfx::makeRef(kQuad.data(), sizeof(kQuad)));
    state->layout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord1, 1, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord3, 4, bgfx::AttribType::Float)
        .end();
    return std::unique_ptr<SpriteBillboards>(new SpriteBillboards(std::move(state)));
}

SpriteBillboards::~SpriteBillboards() {
    m_state->pictures.clear();
    bgfx::destroy(m_state->quad);
    bgfx::destroy(m_state->uvOffset);
    bgfx::destroy(m_state->color);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->outlineStep);
    bgfx::destroy(m_state->outline);
    bgfx::destroy(m_state->program);
}

void SpriteBillboards::draw(const Camera& camera, std::span<const assets::SpritePlacement> sprites,
                            const data::SpriteFrameTable& frames, double seconds,
                            const std::vector<bool>& sectors, const IndoorLighting& lighting,
                            bool reflection) {
    m_state->drawn = 0;
    m_state->last.clear();
    // Upright, turned to the camera around the world z axis.
    Vec3 right = camera.right();
    right.z = 0.0f;
    if (glm::length(right) < 1e-4f) {
        return;
    }
    right = glm::normalize(right);
    const Vec3 up(0.0f, 0.0f, 1.0f);

    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z |
                           BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA;
    for (std::size_t index = 0; index < sprites.size(); ++index) {
        const auto& sprite = sprites[index];
        if (!sectors.empty() && sprite.sector != 0 &&
            (sprite.sector >= sectors.size() || !sectors[sprite.sector])) {
            continue;
        }
        const int view = assets::spriteView(sprite.position, sprite.yaw, camera.position);
        const auto image =
            assets::spriteImage(frames, sprite.firstFrame, sprite.seconds.value_or(seconds), view);
        if (image.sprite.empty()) {
            continue;
        }
        const auto& picture = m_state->picture(image.sprite, image.paletteId);
        const Texture& texture = picture.texture;
        if (!texture.valid() || bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        const float width = picture.drawn.x * image.scale * sprite.size;
        const float height = picture.drawn.y * image.scale * sprite.size;
        // An object whose frame says so has its middle at its point (a
        // missile in flight: read from the exe, FUN_00433e40).
        const bool mark = sprite.kind == assets::SpritePlacement::Kind::Mark;
        const bool centred = mark || (image.centred && sprite.kind == assets::SpritePlacement::Kind::Object);
        Vec3 base = centred ? sprite.position - (up * (height * 0.5f)) : sprite.position;
        if (mark) {
            // Before the monster it is on, whose plane it would share.
            constexpr float kBefore = 8.0f;
            const Vec3 toEye = camera.position - sprite.position;
            const float far = glm::length(toEye);
            base += far > kBefore ? toEye * (kBefore / far) : Vec3(0.0f);
        }
        const Vec3 left = base - (right * (width * 0.5f));
        const Vec3 rightEdge = base + (right * (width * 0.5f));
        m_state->last.push_back({.sprite = index,
                                 .left = left,
                                 .right = right,
                                 .width = width,
                                 .height = height,
                                 .mirrored = image.mirrored,
                                 .mark = mark,
                                 .picture = &picture});
        if (sprite.modelled) {
            continue;
        }
        const float u0 = image.mirrored ? 1.0f : 0.0f;
        const float u1 = 1.0f - u0;

        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const Vec3 topLeft = left + (up * height);
        const Vec3 topRight = rightEdge + (up * height);
        const auto corner = [](Vec3 p, float u, float tv) {
            return Vertex{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv, .darkness = 0.0f};
        };
        v[0] = corner(left, u0, 1.0f);
        v[1] = corner(rightEdge, u1, 1.0f);
        v[2] = corner(topRight, u1, 0.0f);
        v[3] = corner(topLeft, u0, 0.0f);

        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{texture.handle()},
                         texture.worldSampler(true, true));
        // One brightness for the whole sprite, from the middle of its picture.
        std::array<float, 4> tint = kWhite;
        Vec4 shadowPoint(0.0f);
        Vec4 shade(1.0f);
        Vec4 firePoint(0.0f);
        if (lighting.enabled && !image.luminous) {
            const Vec3 middle = base + (up * (height * 0.5f));
            const float depth = glm::dot(middle - camera.position, camera.forward());
            if (lighting.daylight.on) {
                constexpr float kDark = 31.0f;
                const float near = assets::shade(kDark, assets::kFullDarknessDepth, middle, lighting.lights);
                const Vec3 light = glm::max(assets::daylit(lighting.daylight, Vec3(0.0f)), Vec3(near));
                tint = {light.x, light.y, light.z, 1.0f};
                // In a shadow, of a house or of a cloud, only the sky's light
                // and the lights near. The point is taken towards the light
                // by more than the sprite's size: on the same way of the
                // light, so what stands before it still shades it, but
                // before its own outline in the shadows, which would shade
                // it by a hair one frame and not the next.
                const float clear = std::max(width, height) + 32.0f;
                shadowPoint = Vec4(middle + (lighting.daylight.direction * clear), 1.0f);
                shade = Vec4(glm::max(lighting.daylight.ambient, Vec3(near)), 1.0f);
            } else {
                const float brightness =
                    lighting.uniformDarkness >= 0.0f
                        ? assets::shade(lighting.uniformDarkness, assets::kFullDarknessDepth, middle,
                                        lighting.lights)
                        : assets::shade(sprite.darkness, depth / lighting.reach, middle, lighting.lights);
                tint = {brightness, brightness, brightness, 1.0f};
            }
            // Our fires' light over the rest, shadowed, in the shader.
            firePoint = Vec4(middle, std::max(width, height));
        }
        m_state->lighting.set({.enabled = false,
                               .lights = {},
                               .fires = lighting.fires,
                               .fireShadows = lighting.fireShadows,
                               .firePoint = firePoint,
                               .fog = lighting.fog,
                               .fogEdge = lighting.fogEdge,
                               .mist = lighting.mist,
                               .mistRange = lighting.mistRange,
                               .daylight = lighting.daylight,
                               .shadows = lighting.shadows,
                               .shadowPoint = shadowPoint,
                               .shade = shade,
                               .cloudPlane = lighting.cloudPlane,
                               .clouds = lighting.clouds,
                               .sky = lighting.sky,
                               .eye = lighting.eye,
                               .waterColour = lighting.waterColour,
                               .clip = lighting.clip,
                               .waterSeconds = lighting.waterSeconds},
                              false, false, picture.fallingWater && lighting.enabled);
        bgfx::setUniform(m_state->color, tint.data());
        constexpr std::array<float, 4> kNoOffset{};
        bgfx::setUniform(m_state->uvOffset, kNoOffset.data());
        bgfx::setState(kState);
        render::submit(reflection ? kReflectionView : kWorldSpriteView, m_state->program);
        ++m_state->drawn;
    }
}

void SpriteBillboards::drawOutline(const Camera& camera, std::size_t index, Vec4 colour, float viewHeight,
                                   float pixels) {
    const auto drawn = std::ranges::find(m_state->last, index, &State::Drawn::sprite);
    if (drawn == m_state->last.end() || drawn->picture == nullptr || !drawn->picture->texture.valid() ||
        bgfx::getAvailTransientVertexBuffer(4, m_state->outlineLayout) < 4) {
        return;
    }
    const Vec3 up(0.0f, 0.0f, 1.0f);
    const Vec3 middle = drawn->left + (drawn->right * (drawn->width * 0.5f)) + (up * (drawn->height * 0.5f));
    const float depth = glm::dot(middle - camera.position, camera.forward());
    if (depth <= 0.0f) {
        return;
    }
    const Vec2 step =
        outlineStep(Vec2(drawn->width, drawn->height), depth, camera.fieldOfView, viewHeight, pixels);
    // The billboard grown by the outline's width each way, its texture
    // coordinates past 0 and 1 as far.
    const Vec2 grow = step * Vec2(drawn->width, drawn->height);
    const Vec3 left = drawn->left - (drawn->right * grow.x) - (up * grow.y);
    const Vec3 rightEdge = drawn->left + (drawn->right * (drawn->width + grow.x)) - (up * grow.y);
    const float top = drawn->height + (2.0f * grow.y);
    const float u0 = drawn->mirrored ? 1.0f + step.x : -step.x;
    const float u1 = 1.0f - u0;
    struct Corner {
        float x, y, z, u, v;
    };
    bgfx::TransientVertexBuffer vertices{};
    bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->outlineLayout);
    auto* v = reinterpret_cast<Corner*>(vertices.data);
    const auto corner = [](Vec3 p, float u, float tv) {
        return Corner{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv};
    };
    v[0] = corner(left, u0, 1.0f + step.y);
    v[1] = corner(rightEdge, u1, 1.0f + step.y);
    v[2] = corner(rightEdge + (up * top), u1, -step.y);
    v[3] = corner(left + (up * top), u0, -step.y);
    bgfx::setVertexBuffer(0, &vertices);
    bgfx::setIndexBuffer(m_state->quad);
    bgfx::setTexture(0, m_state->sampler, bgfx::TextureHandle{drawn->picture->texture.handle()},
                     drawn->picture->texture.worldSampler(true, true));
    bgfx::setUniform(m_state->color, &colour);
    const Vec4 steps(step, 0.0f, 0.0f);
    bgfx::setUniform(m_state->outlineStep, &steps);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL |
                   BGFX_STATE_MSAA);
    render::submit(kWorldBallView, m_state->outline);
}

void SpriteBillboards::drawShadows(const ShadowMap& shadows,
                                   const std::array<ShadowCascade, kShadowCascades>& cascades,
                                   std::span<const assets::SpritePlacement> sprites,
                                   const data::SpriteFrameTable& frames, double seconds, Vec3 towardsLight) {
    // Upright, across the light's way over the ground; with the light
    // straight above, any way.
    Vec3 right(-towardsLight.y, towardsLight.x, 0.0f);
    right = glm::length(right) > 1.0e-3f ? glm::normalize(right) : Vec3(1.0f, 0.0f, 0.0f);
    const Vec3 up(0.0f, 0.0f, 1.0f);
    // Seen from far towards the light, for the side of its picture.
    constexpr float kFar = 100000.0f;
    for (const auto& sprite : sprites) {
        if (sprite.kind == assets::SpritePlacement::Kind::Mark || sprite.modelled) {
            continue;
        }
        const Vec3 from = sprite.position + (towardsLight * kFar);
        const int view = assets::spriteView(sprite.position, sprite.yaw, from);
        const auto image =
            assets::spriteImage(frames, sprite.firstFrame, sprite.seconds.value_or(seconds), view);
        if (image.sprite.empty() || image.luminous) {
            continue;
        }
        const auto& picture = m_state->picture(image.sprite, image.paletteId);
        const Texture& texture = picture.texture;
        if (!texture.valid() || bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        const float width = picture.drawn.x * image.scale * sprite.size;
        const float height = picture.drawn.y * image.scale * sprite.size;
        const bool centred = image.centred && sprite.kind == assets::SpritePlacement::Kind::Object;
        const Vec3 base = centred ? sprite.position - (up * (height * 0.5f)) : sprite.position;
        const Vec3 left = base - (right * (width * 0.5f));
        const Vec3 rightEdge = base + (right * (width * 0.5f));
        const float u0 = image.mirrored ? 1.0f : 0.0f;
        const float u1 = 1.0f - u0;
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const auto corner = [](Vec3 p, float u, float tv) {
            return Vertex{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv, .darkness = 0.0f};
        };
        v[0] = corner(left, u0, 1.0f);
        v[1] = corner(rightEdge, u1, 1.0f);
        v[2] = corner(rightEdge + (up * height), u1, 0.0f);
        v[3] = corner(left + (up * height), u0, 0.0f);
        // Into the squares it may cast into: near enough to their middle.
        const float size = std::max(width, height);
        for (std::size_t cascade = 0; cascade < kShadowCascades; ++cascade) {
            const Vec3 off = sprite.position - cascades[cascade].centre;
            const float reach = (kShadowReach[cascade] * 1.5f) + (size * 4.0f);
            if ((off.x * off.x) + (off.y * off.y) > reach * reach) {
                continue;
            }
            bgfx::setVertexBuffer(0, &vertices);
            bgfx::setIndexBuffer(m_state->quad);
            shadows.submit(cascade, texture.handle());
        }
    }
}

void SpriteBillboards::drawFireShadows(const FireShadows& shadows,
                                       std::span<const assets::SpritePlacement> sprites,
                                       const data::SpriteFrameTable& frames, double seconds) {
    const Vec3 up(0.0f, 0.0f, 1.0f);
    for (std::size_t fire = 0; fire < shadows.count(); ++fire) {
        const auto& light = shadows.light(fire);
        for (const auto& sprite : sprites) {
            if (sprite.kind == assets::SpritePlacement::Kind::Mark || sprite.modelled) {
                continue;
            }
            const Vec3 off = sprite.position - light.position;
            const float flat = std::sqrt((off.x * off.x) + (off.y * off.y));
            if (flat > light.radius + 256.0f || flat < 32.0f) {
                continue; // beyond its reach, or the fire's own decoration
            }
            const int view = assets::spriteView(sprite.position, sprite.yaw, light.position);
            const auto image =
                assets::spriteImage(frames, sprite.firstFrame, sprite.seconds.value_or(seconds), view);
            if (image.sprite.empty() || image.luminous) {
                continue;
            }
            const auto& picture = m_state->picture(image.sprite, image.paletteId);
            const Texture& texture = picture.texture;
            if (!texture.valid() || bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
                continue;
            }
            // Upright, across the way from the fire.
            const Vec3 right(-off.y / flat, off.x / flat, 0.0f);
            const float width = picture.drawn.x * image.scale * sprite.size;
            const float height = picture.drawn.y * image.scale * sprite.size;
            const bool centred = image.centred && sprite.kind == assets::SpritePlacement::Kind::Object;
            const Vec3 base = centred ? sprite.position - (up * (height * 0.5f)) : sprite.position;
            const Vec3 left = base - (right * (width * 0.5f));
            const Vec3 rightEdge = base + (right * (width * 0.5f));
            const float u0 = image.mirrored ? 1.0f : 0.0f;
            const float u1 = 1.0f - u0;
            bgfx::TransientVertexBuffer vertices{};
            bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
            auto* v = reinterpret_cast<Vertex*>(vertices.data);
            const auto corner = [](Vec3 p, float u, float tv) {
                return Vertex{.x = p.x, .y = p.y, .z = p.z, .u = u, .v = tv, .darkness = 0.0f};
            };
            v[0] = corner(left, u0, 1.0f);
            v[1] = corner(rightEdge, u1, 1.0f);
            v[2] = corner(rightEdge + (up * height), u1, 0.0f);
            v[3] = corner(left + (up * height), u0, 0.0f);
            for (std::size_t side = 0; side < kFireShadowSides; ++side) {
                bgfx::setVertexBuffer(0, &vertices);
                bgfx::setIndexBuffer(m_state->quad);
                shadows.submit(fire, side, texture.handle());
            }
        }
    }
}

std::vector<SpriteBillboards::Board> SpriteBillboards::boards() const {
    std::vector<Board> out;
    out.reserve(m_state->last.size());
    for (const auto& drawn : m_state->last) {
        // `right` of a drawn billboard is its direction; its right edge is a width along it.
        out.push_back({.sprite = drawn.sprite,
                       .left = drawn.left,
                       .right = drawn.left + (drawn.right * drawn.width),
                       .height = drawn.height});
    }
    return out;
}

std::size_t SpriteBillboards::drawnSprites() const {
    return m_state->drawn;
}

void SpriteBillboards::preload(std::span<const assets::SpritePlacement> sprites,
                               const data::SpriteFrameTable& frames) {
    for (const auto& [sprite, palette] : pictures(sprites, frames)) {
        load(sprite, palette);
    }
}

void SpriteBillboards::load(const std::string& sprite, int paletteId) {
    (void)m_state->picture(sprite, paletteId);
}

std::vector<std::pair<std::string, int>>
SpriteBillboards::pictures(std::span<const assets::SpritePlacement> sprites,
                           const data::SpriteFrameTable& frames) {
    // Each group once, each of its pictures once.
    std::set<std::size_t> groups;
    for (const auto& sprite : sprites) {
        groups.insert(sprite.firstFrame);
        for (const auto& pose : sprite.poses) {
            if (pose) {
                groups.insert(*pose);
            }
        }
    }
    std::set<std::pair<std::string, int>> pictures;
    constexpr int kSides = 8;
    for (const auto first : groups) {
        for (const auto& frame : frames.group(first)) {
            for (int side = 0; side < kSides; ++side) {
                auto view = frame.view(side);
                if (!view.sprite.empty()) {
                    pictures.emplace(std::move(view.sprite), frame.paletteId);
                }
            }
        }
    }
    return {pictures.begin(), pictures.end()};
}

std::optional<SpriteBillboards::Picked> SpriteBillboards::pick(Vec3 eye, Vec3 direction) const {
    const float length = glm::length(direction);
    if (length <= 0.0f) {
        return std::nullopt;
    }
    direction /= length;
    std::optional<Picked> best;
    for (const auto& drawn : m_state->last) {
        const auto hit = rayBillboard(drawn.left, drawn.right, drawn.width, drawn.height, eye, direction);
        if (!hit || drawn.mark || (best && best->distance <= hit->distance) || drawn.picture == nullptr) {
            continue;
        }
        const auto& picture = *drawn.picture;
        const float u = drawn.mirrored ? 1.0f - hit->uv.x : hit->uv.x;
        const auto x = std::min(static_cast<int>(u * static_cast<float>(picture.size.x)), picture.size.x - 1);
        const auto y =
            std::min(static_cast<int>(hit->uv.y * static_cast<float>(picture.size.y)), picture.size.y - 1);
        const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.size.x)) +
                        static_cast<std::size_t>(x);
        if (x < 0 || y < 0 || at >= picture.shows.size() || picture.shows[at] == 0) {
            continue;
        }
        best = Picked{.sprite = drawn.sprite, .distance = hit->distance};
    }
    return best;
}

} // namespace mm6r::render
