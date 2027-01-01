#include "mm6r/render/fire_effects.h"

#include "mm6r/shaders/fire.h"
#include "mm6r/shaders/plasma.h"
#include "mm6r/shaders/smoke.h"

#include <bgfx/bgfx.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

namespace {

// The fire's shape in the pixels of its picture, by the shaft's width at its
// top: the rag a little wider than the shaft and as tall as it is wide, the
// flame's body a little wider than the rag (fitted to the original's torch).
constexpr float kRagRadius = 0.55f;
constexpr float kRagHeight = 1.0f;
constexpr float kFlameRadius = 0.77f;
// Where the flame leaves the top and how wide its body is soon above: on a
// rag round the whole of its top, as wide as the flame by its sides, and a
// little wider soon above; out of an open cup (the iron torch's ball, the
// user's account) as wide as its opening, narrowing from there.
constexpr float kRagMouth = 1.05f; // of the rag's radius
constexpr float kRagBody = 1.15f;
constexpr float kCupMouth = 0.45f; // of the cup's width
constexpr float kCupBody = 0.45f;
// How far the tongues sway out of the flame's radius and rise over its
// height, as the shader takes it.
constexpr float kReach = 4.0f;
// A fire's floor in the shader: its steps two to a vector
// (assets::kFloorSteps), a step not given at a column never reached.
constexpr u16 kFloorVectors = 3;
constexpr float kNoColumn = 1.0e6f;
// A free flame leans farther aside, its roots go deeper and its tongues fly
// higher (the shader's FREE_TALLEST).
constexpr float kFreeReach = 20.0f;
constexpr float kFreeDepth = 8.0f;
constexpr float kFreeTallest = 1.35f;

// How far a ball's boiling edge may stand out of its radius; a rock's fire
// round it, past which its tail runs (the shader's ROCK_FIRE, and a margin
// for its torn edge).
constexpr float kBallReach = 1.3f;
constexpr float kRockReach = 1.1f;
// A burst rising as a bush of flame: drawn about a middle lifted this much
// of its size over where it hit (the shader's RISE_BASE), its flames up to
// a little over its size above that middle, its sparks flung as far.
constexpr float kRiseLift = 0.3f;
constexpr float kRiseReach = 2.6f;
// A fire engulfing a monster, in halves of its height about its middle: from
// its feet to where it rises off over its head (the shader's ENGULF_LIFT,
// ENGULF_TOP, ENGULF_OFF), as wide as the monster with a margin (half its
// width against its half height, within a slim one's and a squat one's).
constexpr float kEngulfLift = 0.3f;
constexpr float kEngulfReach = 2.3f;
constexpr float kEngulfWider = 1.5f;
constexpr float kEngulfThinnest = 0.45f;
constexpr float kEngulfWidest = 1.6f;
// How the balls of plasma and the puffs of smoke are drawn: by their light
// and how much they cover, hidden by what stands before them (FireEffects::warm
// makes their pipelines with it).
constexpr u64 kGlowState = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
// What the shader draws (u_ballBurst.y).
enum class BallLook : std::uint8_t { Ball, Rock, Flame, Rise, Engulf };
// Its own seconds kept small, for the precision of the noise: within a while
// after which every drift of the noise has gone whole rounds of its 289
// cells, so that nothing jumps.
constexpr double kRound = 2890.0;

struct Vertex {
    float x, y, z;
};

} // namespace

struct FireEffects::State {
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle base = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle shape = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle eye = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle mouth = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle form = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sheet = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle floor = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle maskSampler = BGFX_INVALID_HANDLE;
    // Bound for a fire of no shape, so that every backend has a texture there.
    bgfx::TextureHandle noMask = BGFX_INVALID_HANDLE;
    struct Shape {
        bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
        FireShape shape;
    };
    std::vector<Shape> shapes;
    bgfx::ProgramHandle ball = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ballAt = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ballEye = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ballBurst = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ballWay = BGFX_INVALID_HANDLE;
    bgfx::ProgramHandle smoke = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle puffAt = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle puffLook = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle puffEye = BGFX_INVALID_HANDLE;
    bgfx::IndexBufferHandle quad = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
};

FireEffects::FireEffects(std::unique_ptr<State> state) : m_state(std::move(state)) {}

core::Result<std::unique_ptr<FireEffects>> FireEffects::create() {
    auto program = loadProgram(shaders::kShader_vs_fire, shaders::kShader_fs_fire);
    if (!program) {
        return program.error();
    }
    auto ball = loadProgram(shaders::kShader_vs_plasma, shaders::kShader_fs_plasma);
    if (!ball) {
        bgfx::destroy(program.value());
        return ball.error();
    }
    auto smoke = loadProgram(shaders::kShader_vs_smoke, shaders::kShader_fs_smoke);
    if (!smoke) {
        bgfx::destroy(program.value());
        bgfx::destroy(ball.value());
        return smoke.error();
    }
    auto state = std::make_unique<State>();
    state->program = program.value();
    state->ball = ball.value();
    state->smoke = smoke.value();
    state->puffAt = bgfx::createUniform("u_puffAt", bgfx::UniformType::Vec4);
    state->puffLook = bgfx::createUniform("u_puffLook", bgfx::UniformType::Vec4);
    state->puffEye = bgfx::createUniform("u_puffEye", bgfx::UniformType::Vec4);
    state->ballAt = bgfx::createUniform("u_ballAt", bgfx::UniformType::Vec4);
    state->ballEye = bgfx::createUniform("u_ballEye", bgfx::UniformType::Vec4);
    state->ballBurst = bgfx::createUniform("u_ballBurst", bgfx::UniformType::Vec4);
    state->ballWay = bgfx::createUniform("u_ballWay", bgfx::UniformType::Vec4);
    state->base = bgfx::createUniform("u_fireBase", bgfx::UniformType::Vec4);
    state->shape = bgfx::createUniform("u_fireShape", bgfx::UniformType::Vec4);
    state->eye = bgfx::createUniform("u_fireEye", bgfx::UniformType::Vec4);
    state->mouth = bgfx::createUniform("u_fireMouth", bgfx::UniformType::Vec4);
    state->form = bgfx::createUniform("u_fireForm", bgfx::UniformType::Vec4);
    state->sheet = bgfx::createUniform("u_fireSheet", bgfx::UniformType::Vec4);
    state->floor = bgfx::createUniform("u_fireFloor", bgfx::UniformType::Vec4, kFloorVectors);
    state->maskSampler = bgfx::createUniform("s_fireMask", bgfx::UniformType::Sampler);
    static constexpr std::array<u8, 4> kNone{0, 0, 0, 0};
    state->noMask = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_POINT,
                                          bgfx::copy(kNone.data(), sizeof(kNone)));
    static constexpr std::array<u16, 6> kQuad{0, 1, 2, 0, 2, 3};
    state->quad = bgfx::createIndexBuffer(bgfx::makeRef(kQuad.data(), sizeof(kQuad)));
    state->layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
    return std::unique_ptr<FireEffects>(new FireEffects(std::move(state)));
}

FireEffects::~FireEffects() {
    for (const auto& shape : m_state->shapes) {
        bgfx::destroy(shape.texture);
    }
    bgfx::destroy(m_state->noMask);
    bgfx::destroy(m_state->maskSampler);
    bgfx::destroy(m_state->floor);
    bgfx::destroy(m_state->sheet);
    bgfx::destroy(m_state->quad);
    bgfx::destroy(m_state->form);
    bgfx::destroy(m_state->mouth);
    bgfx::destroy(m_state->eye);
    bgfx::destroy(m_state->shape);
    bgfx::destroy(m_state->base);
    bgfx::destroy(m_state->program);
    bgfx::destroy(m_state->ballBurst);
    bgfx::destroy(m_state->ballWay);
    bgfx::destroy(m_state->ballEye);
    bgfx::destroy(m_state->ballAt);
    bgfx::destroy(m_state->ball);
    bgfx::destroy(m_state->puffEye);
    bgfx::destroy(m_state->puffLook);
    bgfx::destroy(m_state->puffAt);
    bgfx::destroy(m_state->smoke);
}

void FireEffects::setShapes(std::span<const FireShape> shapes) {
    for (const auto& shape : m_state->shapes) {
        bgfx::destroy(shape.texture);
    }
    m_state->shapes.clear();
    for (const auto& shape : shapes) {
        const auto& mask = shape.mask;
        const auto bytes = static_cast<u32>(mask.pixels().size() * sizeof(core::Rgba8));
        const auto texture =
            bgfx::createTexture2D(static_cast<u16>(mask.width()), static_cast<u16>(mask.height()), false, 1,
                                  bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP,
                                  bgfx::copy(mask.pixels().data(), bytes));
        m_state->shapes.push_back({.texture = texture, .shape = shape});
    }
}

void FireEffects::drawSmoke(const Camera& camera, std::span<const SmokePuff> puffs, double seconds,
                            const std::vector<bool>& sectors, bool reflection) {
    const Vec3 forward = camera.forward();
    const Vec3 right = glm::normalize(camera.right());
    const Vec3 up = glm::normalize(glm::cross(right, forward));
    constexpr u64 kState = kGlowState;
    // The farthest first, the nearer laid over them.
    std::vector<const SmokePuff*> order;
    for (const auto& puff : puffs) {
        if (puff.radius <= 0.0f || (puff.sector != 0 && !sectors.empty() &&
                                    (puff.sector >= sectors.size() || !sectors[puff.sector]))) {
            continue;
        }
        order.push_back(&puff);
    }
    std::ranges::sort(order, std::greater{}, [&camera](const SmokePuff* puff) {
        return glm::length(puff->middle - camera.position);
    });
    const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, 0.0f};
    for (const auto* puff : order) {
        if (glm::length(camera.position - puff->middle) <= puff->radius ||
            bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const auto corner = [&](float x, float y) {
            const Vec3 p = puff->middle + (right * (x * puff->radius)) + (up * (y * puff->radius));
            return Vertex{.x = p.x, .y = p.y, .z = p.z};
        };
        v[0] = corner(-1.0f, -1.0f);
        v[1] = corner(1.0f, -1.0f);
        v[2] = corner(1.0f, 1.0f);
        v[3] = corner(-1.0f, 1.0f);
        const auto own = static_cast<float>(std::fmod(seconds + static_cast<double>(puff->seed), kRound));
        const std::array<float, 4> at{puff->middle.x, puff->middle.y, puff->middle.z, puff->radius};
        const std::array<float, 4> look{puff->age, puff->seed, own, std::max(puff->fire, 0.01f)};
        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setUniform(m_state->puffAt, at.data());
        bgfx::setUniform(m_state->puffLook, look.data());
        bgfx::setUniform(m_state->puffEye, eye.data());
        bgfx::setState(kState);
        render::submit(reflection ? kReflectionView : kWorldSmokeView, m_state->smoke);
    }
}

void FireEffects::drawBalls(const Camera& camera, std::span<const PlasmaBall> balls, double seconds,
                            const std::vector<bool>& sectors, bool reflection) {
    const Vec3 forward = camera.forward();
    const Vec3 right = glm::normalize(camera.right());
    const Vec3 up = glm::normalize(glm::cross(right, forward));
    constexpr u64 kState = kGlowState;
    for (const auto& ball : balls) {
        if (ball.sector != 0 && !sectors.empty() &&
            (ball.sector >= sectors.size() || !sectors[ball.sector])) {
            continue;
        }
        const float size = ball.radius * ball.swell;
        // A rock or a lump of flame flying: its fire round it and its tail;
        // the sphere about its middle holds both. A rising burst: its bush
        // of flame over where it hit.
        const bool flying = ball.burst < 0.0f;
        BallLook look = BallLook::Ball;
        if (flying && ball.rock) {
            look = BallLook::Rock;
        } else if (flying && ball.tail > 0.0f) {
            look = BallLook::Flame;
        } else if (!flying && ball.rise) {
            look = BallLook::Rise;
        } else if (ball.engulf) {
            look = BallLook::Engulf;
        }
        float reach = kBallReach;
        float tail = ball.tail;
        Vec3 middle = ball.middle;
        if (look == BallLook::Rock || look == BallLook::Flame) {
            reach = kRockReach + ball.tail;
        } else if (look == BallLook::Rise) {
            reach = kRiseReach;
            middle.z += size * kRiseLift;
        } else if (look == BallLook::Engulf) {
            tail = std::clamp((ball.tail * kEngulfWider) + 0.1f, kEngulfThinnest, kEngulfWidest);
            reach = kEngulfReach + (0.6f * tail);
            middle.z += size * kEngulfLift;
        }
        const float radius = size * reach;
        const Vec3 toEye = camera.position - middle;
        const float distance = glm::length(toEye);
        // Nothing is drawn with the eye in it, a burst neither (the user's
        // choice: a monster's bolt bursting on the party, drawn over the whole
        // view, cost the graphics card tens of milliseconds a frame); its
        // light and its sound tell of it.
        if (ball.radius <= 0.0f || distance <= radius * 1.05f ||
            bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        // Turned to the eye before the ball, so that it covers the ball seen.
        const Vec3 front = middle + (toEye * (radius / distance));
        const float half = radius;
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const auto corner = [&](float x, float y) {
            const Vec3 p = front + (right * (x * half)) + (up * (y * half));
            return Vertex{.x = p.x, .y = p.y, .z = p.z};
        };
        v[0] = corner(-1.0f, -1.0f);
        v[1] = corner(1.0f, -1.0f);
        v[2] = corner(1.0f, 1.0f);
        v[3] = corner(-1.0f, 1.0f);
        const auto own = static_cast<float>(std::fmod(seconds + static_cast<double>(ball.seed), kRound));
        const std::array<float, 4> at{middle.x, middle.y, middle.z, size};
        const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, own};
        const std::array<float, 4> burst{ball.burst, static_cast<float>(look), ball.flash ? 1.0f : 0.0f,
                                         reach};
        const std::array<float, 4> way{ball.way.x, ball.way.y, ball.way.z, tail};
        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setUniform(m_state->ballAt, at.data());
        bgfx::setUniform(m_state->ballEye, eye.data());
        bgfx::setUniform(m_state->ballBurst, burst.data());
        bgfx::setUniform(m_state->ballWay, way.data());
        bgfx::setState(kState);
        render::submit(reflection ? kReflectionView : kWorldBallView, m_state->ball);
    }
}

void FireEffects::warm(bool reflection) {
    // A quad of no area with each program, drawn as they draw: nothing shows,
    // but the driver makes their pipelines now.
    for (const auto program : {m_state->ball, m_state->smoke}) {
        if (bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            return;
        }
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        for (int i = 0; i < 4; ++i) {
            v[i] = Vertex{.x = 0.0f, .y = 0.0f, .z = 0.0f};
        }
        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setState(kGlowState);
        render::submit(reflection ? kReflectionView : kWorldFlameView, program);
    }
}

void FireEffects::draw(const Camera& camera, std::span<const Fire> fires, double seconds,
                       const std::vector<bool>& sectors, bool reflection) {
    const Vec3 forward = camera.forward();
    const Vec3 right = glm::normalize(camera.right());
    const Vec3 up = glm::normalize(glm::cross(right, forward));
    // The sprites' own right: level, square to the eye's direction.
    const Vec3 level{right.x, right.y, 0.0f};
    const Vec3 aside = glm::length(level) > 0.0f ? glm::normalize(level) : Vec3(1.0f, 0.0f, 0.0f);
    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    for (const auto& fire : fires) {
        if (fire.sector != 0 && !sectors.empty() &&
            (fire.sector >= sectors.size() || !sectors[fire.sector])) {
            continue;
        }
        if (fire.head <= 0.0f || fire.flame <= 0.0f || fire.pixel <= 0.0f) {
            continue;
        }
        const Vec3 seat = fire.base + (aside * (fire.across * fire.pixel));
        // Without a rag its height is 0: the shader then draws no rag and no
        // flame below the top.
        const float ragRadius = kRagRadius * fire.head;
        const float ragHeight = fire.rag ? kRagHeight * fire.head : 0.0f;
        const float leaving = fire.rag ? kRagMouth * ragRadius : kCupMouth * fire.head;
        const std::array<float, 4> mouth{fire.mouth > 0.0f ? fire.mouth / 2.0f : leaving,
                                         fire.rag ? kRagBody * ragRadius : kCupBody * fire.head,
                                         fire.pileDepth, fire.pileWidth / 2.0f};
        const float flameRadius = kFlameRadius * fire.head;
        // The sphere round the fire's cylinder, in map units.
        const float low =
            -std::max({ragHeight, fire.pileDepth, fire.roots}) - (fire.free ? kFreeDepth : 1.0f);
        const float high = (fire.flame * (fire.free ? kFreeTallest : 1.0f)) + fire.dome + kReach;
        const float across =
            std::max({flameRadius, fire.pileWidth / 2.0f, mouth[0]}) + (fire.free ? kFreeReach : kReach);
        const float half = (high - low) / 2.0f;
        const Vec3 middle = seat + (Vec3(0.0f, 0.0f, 1.0f) * ((low + half) * fire.pixel));
        const float radius = std::sqrt((across * across) + (half * half)) * fire.pixel;
        const Vec3 toEye = camera.position - middle;
        const float distance = glm::length(toEye);
        // Turned to the eye before the sphere, so that what stands behind
        // (the shaft) does not hide it and its side covers the sphere seen.
        if (distance <= radius * 1.05f || bgfx::getAvailTransientVertexBuffer(4, m_state->layout) < 4) {
            continue;
        }
        const Vec3 front = middle + (toEye * (radius / distance));
        bgfx::TransientVertexBuffer vertices{};
        bgfx::allocTransientVertexBuffer(&vertices, 4, m_state->layout);
        auto* v = reinterpret_cast<Vertex*>(vertices.data);
        const auto corner = [&](float x, float y) {
            const Vec3 p = front + (right * (x * radius)) + (up * (y * radius));
            return Vertex{.x = p.x, .y = p.y, .z = p.z};
        };
        v[0] = corner(-1.0f, -1.0f);
        v[1] = corner(1.0f, -1.0f);
        v[2] = corner(1.0f, 1.0f);
        v[3] = corner(-1.0f, 1.0f);
        const std::array<float, 4> base{seat.x, seat.y, seat.z, fire.pixel};
        const std::array<float, 4> shape{ragRadius, ragHeight, fire.flame, flameRadius};
        // Its own seconds kept small, for the precision of the noise: within
        // a while after which every drift of the shader's noise has gone
        // whole rounds of its 289 cells (0.3, 1.6 and 2.4 a second), so that
        // nothing jumps. A fire of its own pace runs its time faster or slower.
        const auto own = static_cast<float>(
            std::fmod((seconds * static_cast<double>(fire.pace)) + static_cast<double>(fire.seed), kRound));
        const std::array<float, 4> eye{camera.position.x, camera.position.y, camera.position.z, own};
        bgfx::setVertexBuffer(0, &vertices);
        bgfx::setIndexBuffer(m_state->quad);
        bgfx::setUniform(m_state->base, base.data());
        bgfx::setUniform(m_state->shape, shape.data());
        bgfx::setUniform(m_state->eye, eye.data());
        bgfx::setUniform(m_state->mouth, mouth.data());
        const std::array<float, 4> form{fire.free ? 1.0f : 0.0f, fire.free ? fire.roots : fire.dome, aside.x,
                                        aside.y};
        bgfx::setUniform(m_state->form, form.data());
        // Where its seat is in the pictures, and in its original's shape
        // the original's flame on the whole.
        std::array<float, 4> sheet{0.0f, 0.0f, fire.row, fire.column};
        bgfx::TextureHandle mask = m_state->noMask;
        if (fire.shape >= 0 && std::cmp_less(fire.shape, m_state->shapes.size())) {
            const auto& [texture, kept] = m_state->shapes[static_cast<std::size_t>(fire.shape)];
            sheet[0] = static_cast<float>(kept.mask.width());
            sheet[1] = static_cast<float>(kept.mask.height());
            mask = texture;
        }
        // How low it may go: its steps, the rest never reached.
        std::array<float, std::size_t{4} * kFloorVectors> floor{};
        for (std::size_t i = 0; i < floor.size() / 2; ++i) {
            const bool given = i < fire.floor.size();
            floor[2 * i] = given ? fire.floor[i].x : kNoColumn;
            floor[(2 * i) + 1] = given ? fire.floor[i].y : 0.0f;
        }
        bgfx::setTexture(0, m_state->maskSampler, mask);
        bgfx::setUniform(m_state->sheet, sheet.data());
        bgfx::setUniform(m_state->floor, floor.data(), kFloorVectors);
        bgfx::setState(kState);
        render::submit(reflection ? kReflectionView : kWorldFlameView, m_state->program);
    }
}

} // namespace mm6r::render
