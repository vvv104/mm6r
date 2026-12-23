#include "mm6r/assets/texture_seams.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <unordered_map>
#include <utility>

namespace mm6r::assets {

namespace {

// Slack of the copy a range lies within (fs_world.sc has the same).
constexpr float kSlack = 0.001f;

struct Colour {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

[[nodiscard]] float brightness(const Colour& c) noexcept {
    return ((0.299f * c.r) + (0.587f * c.g) + (0.114f * c.b)) / 255.0f;
}

// The texel `i` of a row of `size`: held at the ends or repeated.
[[nodiscard]] u32 texelOf(i64 i, u32 size, bool held) noexcept {
    const auto n = static_cast<i64>(size);
    if (held) {
        return static_cast<u32>(std::clamp<i64>(i, 0, n - 1));
    }
    return static_cast<u32>(((i % n) + n) % n);
}

// `image` at `uv` (in copies of it), smoothed between its four nearest
// texels as a GPU's sampler does, held at its edges across u (`holdU`) and v
// (`holdV`) or repeated.
[[nodiscard]] Colour bilinear(const core::Image& image, Vec2 uv, bool holdU, bool holdV) {
    const float x = (uv.x * static_cast<float>(image.width())) - 0.5f;
    const float y = (uv.y * static_cast<float>(image.height())) - 0.5f;
    const float x0 = std::floor(x);
    const float y0 = std::floor(y);
    const float fx = x - x0;
    const float fy = y - y0;
    const auto ix = static_cast<i64>(x0);
    const auto iy = static_cast<i64>(y0);
    Colour out;
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 2; ++dx) {
            const float weight = (dx == 1 ? fx : 1.0f - fx) * (dy == 1 ? fy : 1.0f - fy);
            const auto& texel =
                image.at(texelOf(ix + dx, image.width(), holdU), texelOf(iy + dy, image.height(), holdV));
            out.r += weight * static_cast<float>(texel.r);
            out.g += weight * static_cast<float>(texel.g);
            out.b += weight * static_cast<float>(texel.b);
            out.a += weight * static_cast<float>(texel.a);
        }
    }
    return out;
}

// `uv` kept `reach` (in texture coordinates) inside the face's range in
// `vertex`, at its middle where the range is narrower; as it is without one.
[[nodiscard]] Vec2 keptInside(Vec2 uv, const WorldVertex& vertex, Vec2 reach) {
    if (vertex.uMin > vertex.uMax) {
        return uv;
    }
    const Vec2 middle((vertex.uMin + vertex.uMax) * 0.5f, (vertex.vMin + vertex.vMax) * 0.5f);
    const Vec2 least = glm::min(Vec2(vertex.uMin, vertex.vMin) + reach, middle);
    const Vec2 most = glm::max(Vec2(vertex.uMax, vertex.vMax) - reach, least);
    return glm::clamp(uv, least, most);
}

// Half a texel of `image` in texture coordinates: how far its smoothing reaches.
[[nodiscard]] Vec2 halfTexel(const core::Image& image) {
    return {0.5f / static_cast<float>(image.width()), 0.5f / static_cast<float>(image.height())};
}

// As the world shader takes a face's texture at `uv` from the level `image`
// of it, by its range in `vertex`: kept inside the range by the reach of its
// smoothing there (half a texel of the level; fs_world.sc takes half the
// pixel's footprint from the slopes of the coordinates, half a texel of
// level 0 at the least), then held at the copy's edges along the axes within
// one copy, else repeated.
[[nodiscard]] Colour asDrawn(const core::Image& image, Vec2 uv, const WorldVertex& vertex) {
    const auto held = heldAxes(vertex);
    const Vec2 kept = keptInside(uv, vertex, halfTexel(image));
    const Vec2 copy(std::floor(vertex.uMin + kSlack), std::floor(vertex.vMin + kSlack));
    const Vec2 within(held.u ? std::clamp(kept.x - copy.x, 0.0f, 1.0f) : kept.x,
                      held.v ? std::clamp(kept.y - copy.y, 0.0f, 1.0f) : kept.y);
    return bilinear(image, within, held.u, held.v);
}

// The face's own texture at `uv`: no texel past its range, repeated along
// the axes it repeats over, else held to its copy; with no range, held to
// the copy there (whether it should run on into the next is not known).
[[nodiscard]] Colour own(const core::Image& image, Vec2 uv, const WorldVertex& vertex) {
    if (vertex.uMin > vertex.uMax) {
        const Vec2 copy(std::floor(uv.x), std::floor(uv.y));
        return bilinear(image, glm::clamp(uv - copy, Vec2(0.0f), Vec2(1.0f)), true, true);
    }
    const auto held = heldAxes(vertex);
    const Vec2 kept = keptInside(uv, vertex, halfTexel(image));
    const Vec2 copy(std::floor(vertex.uMin + kSlack), std::floor(vertex.vMin + kSlack));
    const Vec2 within(held.u ? std::clamp(kept.x - copy.x, 0.0f, 1.0f) : kept.x,
                      held.v ? std::clamp(kept.y - copy.y, 0.0f, 1.0f) : kept.y);
    return bilinear(image, within, held.u, held.v);
}

// One side of an edge: the triangle's two corners on it and its third.
struct Side {
    std::size_t batch = 0;
    u32 a = 0;
    u32 b = 0;
    u32 opposite = 0;
    Vec3 normal{0.0f};
};

using EdgeKey = std::array<i64, 6>;

struct EdgeKeyHash {
    std::size_t operator()(const EdgeKey& key) const noexcept {
        std::size_t h = 1469598103934665603ULL;
        for (const auto v : key) {
            h = (h ^ static_cast<std::size_t>(v)) * 1099511628211ULL;
        }
        return h;
    }
};

[[nodiscard]] Vec3 positionOf(const WorldVertex& v) noexcept {
    return {v.x, v.y, v.z};
}

[[nodiscard]] Vec2 uvOf(const WorldVertex& v) noexcept {
    return {v.u, v.v};
}

[[nodiscard]] std::array<i64, 3> pointKey(const Vec3& p) noexcept {
    constexpr float kGrid = 4.0f; // a quarter of a map unit
    return {std::llround(p.x * kGrid), std::llround(p.y * kGrid), std::llround(p.z * kGrid)};
}

// The levels of one texture, down to `count` or to 1x1, made by halving
// past the ones given.
class LevelCache {
public:
    LevelCache(const TextureLevelsLookup& lookup, std::size_t count) : m_lookup(lookup), m_count(count) {}

    const std::vector<core::Image>& operator()(const std::string& texture) {
        const auto found = m_levels.find(texture);
        if (found != m_levels.end()) {
            return found->second;
        }
        std::vector<core::Image> chain;
        for (const auto& level : m_lookup(texture)) {
            if (chain.size() >= m_count || level.empty()) {
                break;
            }
            chain.push_back(level);
        }
        while (!chain.empty() && chain.size() < m_count &&
               (chain.back().width() > 1 || chain.back().height() > 1)) {
            chain.push_back(core::downsample(chain.back()));
        }
        return m_levels.emplace(texture, std::move(chain)).first->second;
    }

private:
    const TextureLevelsLookup& m_lookup;
    std::size_t m_count;
    std::map<std::string, std::vector<core::Image>, std::less<>> m_levels;
};

// Straight into the triangle `a`, `b`, `o` from its edge `a`-`b`, square to
// it on the triangle's plane, in texture coordinates (by the triangle's
// mapping): as far as from the edge to `o`.
[[nodiscard]] Vec2 inward(const WorldVertex& a, const WorldVertex& b, const WorldVertex& o) {
    const Vec3 edge = positionOf(b) - positionOf(a);
    const Vec3 across = positionOf(o) - positionOf(a);
    const float length = glm::dot(edge, edge);
    const float along = length > 0.0f ? glm::dot(across, edge) / length : 0.0f;
    return (uvOf(o) - uvOf(a)) - (along * (uvOf(b) - uvOf(a)));
}

// A point `texels` of `image` from the edge point `edge` (texture
// coordinates) along `toward` (inward), at most half way across.
[[nodiscard]] Vec2 inside(Vec2 edge, Vec2 toward, const core::Image& image, float texels) {
    const Vec2 inTexels(toward.x * static_cast<float>(image.width()),
                        toward.y * static_cast<float>(image.height()));
    const float length = glm::length(inTexels);
    if (length <= 0.0f) {
        return edge;
    }
    return edge + (toward * std::min(0.5f, texels / length));
}

// How far inside a face its colour is drawn (a fraction of a texel: the pixel
// by the edge) and taken as its own (a strip of the texels by the edge).
constexpr float kDrawnTexels = 0.1f;
constexpr std::array<float, 4> kOwnTexels{0.1f, 0.6f, 1.1f, 1.6f};

} // namespace

HeldAxes heldAxes(const WorldVertex& vertex) noexcept {
    if (vertex.uMin > vertex.uMax) {
        return {};
    }
    const float copyU = std::floor(vertex.uMin + kSlack);
    const float copyV = std::floor(vertex.vMin + kSlack);
    return {.u = vertex.uMax <= copyU + 1.0f + kSlack, .v = vertex.vMax <= copyV + 1.0f + kSlack};
}

std::vector<TextureSeam> findTextureSeams(const WorldMesh& mesh, const TextureLevelsLookup& levels,
                                          const SeamSearch& search) {
    // Every triangle's edges by their two points.
    std::unordered_map<EdgeKey, std::vector<Side>, EdgeKeyHash> edges;
    for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
        const auto& batch = mesh.batches[b];
        if (batch.water) {
            continue;
        }
        const auto& vertices = batch.vertices;
        for (std::size_t i = 0; i + 2 < batch.indices.size(); i += 3) {
            const std::array<u32, 3> corner{batch.indices[i], batch.indices[i + 1], batch.indices[i + 2]};
            if (std::ranges::any_of(corner, [&](u32 c) { return c >= vertices.size(); })) {
                continue;
            }
            const Vec3 p0 = positionOf(vertices[corner[0]]);
            const Vec3 cross =
                glm::cross(positionOf(vertices[corner[1]]) - p0, positionOf(vertices[corner[2]]) - p0);
            if (glm::length(cross) <= 0.0f) {
                continue;
            }
            const Vec3 normal = glm::normalize(cross);
            for (int e = 0; e < 3; ++e) {
                const u32 a = corner[e];
                const u32 c = corner[(e + 1) % 3];
                auto ka = pointKey(positionOf(vertices[a]));
                auto kc = pointKey(positionOf(vertices[c]));
                if (kc < ka) {
                    std::swap(ka, kc);
                }
                const EdgeKey key{ka[0], ka[1], ka[2], kc[0], kc[1], kc[2]};
                edges[key].push_back(
                    {.batch = b, .a = a, .b = c, .opposite = corner[(e + 2) % 3], .normal = normal});
            }
        }
    }

    LevelCache cache(levels, search.levels);
    const float flat = std::cos(search.flatness * std::numbers::pi_v<float> / 180.0f);
    constexpr std::array<float, 3> kAlong{0.25f, 0.5f, 0.75f};
    std::vector<TextureSeam> seams;
    for (const auto& [key, sides] : edges) {
        TextureSeam strongest;
        for (std::size_t i = 0; i < sides.size(); ++i) {
            for (std::size_t j = 0; j < sides.size(); ++j) {
                const Side& drawn = sides[i];
                const Side& next = sides[j];
                // The same face's own triangles (its corners shared) are one surface.
                if (i == j || (drawn.batch == next.batch &&
                               std::minmax(drawn.a, drawn.b) == std::minmax(next.a, next.b))) {
                    continue;
                }
                if (glm::dot(drawn.normal, next.normal) < flat) {
                    continue;
                }
                const auto& batch = mesh.batches[drawn.batch];
                const auto& nextBatch = mesh.batches[next.batch];
                const auto& chain = cache(batch.texture);
                const auto& nextChain = cache(nextBatch.texture);
                const auto& va = batch.vertices[drawn.a];
                const auto& vb = batch.vertices[drawn.b];
                const auto& vo = batch.vertices[drawn.opposite];
                // The next face's corners in the drawn one's order along the edge.
                const bool sameWay =
                    pointKey(positionOf(nextBatch.vertices[next.a])) == pointKey(positionOf(va));
                const auto& na = nextBatch.vertices[sameWay ? next.a : next.b];
                const auto& nb = nextBatch.vertices[sameWay ? next.b : next.a];
                const auto& no = nextBatch.vertices[next.opposite];
                const Vec2 into = inward(va, vb, vo);
                const Vec2 nextInto = inward(na, nb, no);
                for (std::size_t level = 0; level < std::min(chain.size(), nextChain.size()); ++level) {
                    const auto& image = chain[level];
                    const auto& nextImage = nextChain[level];
                    for (const float t : kAlong) {
                        const Vec2 edge = glm::mix(uvOf(va), uvOf(vb), t);
                        const Vec2 nextEdge = glm::mix(uvOf(na), uvOf(nb), t);
                        const Colour shown = asDrawn(image, inside(edge, into, image, kDrawnTexels), va);
                        // The colours of both faces' own texels by the edge.
                        float least = 2.0f;
                        float most = -1.0f;
                        bool clear = shown.a >= 128.0f;
                        for (const float texels : kOwnTexels) {
                            for (const Colour& c :
                                 {own(image, inside(edge, into, image, texels), va),
                                  own(nextImage, inside(nextEdge, nextInto, nextImage, texels), na)}) {
                                clear = clear && c.a >= 128.0f;
                                least = std::min(least, brightness(c));
                                most = std::max(most, brightness(c));
                            }
                        }
                        if (!clear) {
                            continue;
                        }
                        const float s = brightness(shown);
                        const float outside = std::max(s - most, least - s);
                        if (outside > search.contrast && outside > strongest.contrast) {
                            strongest = {.texture = batch.texture,
                                         .at = glm::mix(positionOf(va), positionOf(vb), t),
                                         .level = level,
                                         .contrast = outside};
                        }
                    }
                }
            }
        }
        if (strongest.contrast > 0.0f) {
            seams.push_back(std::move(strongest));
        }
    }
    std::ranges::sort(seams,
                      [](const TextureSeam& x, const TextureSeam& y) { return x.contrast > y.contrast; });
    return seams;
}

} // namespace mm6r::assets
