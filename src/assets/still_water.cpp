#include "mm6r/assets/still_water.h"

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace mm6r::assets {

namespace {

// A number 0..1 for `key` and `salt`, the same each time (splitmix64).
float chance(std::uint64_t key, std::uint64_t salt) {
    std::uint64_t z = key * 0x9E3779B97F4A7C15ULL + salt * 0xBF58476D1CE4E5B9ULL + 0x94D049BB133111EBULL;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    z ^= z >> 31U;
    return static_cast<float>(z >> 40U) / static_cast<float>(1U << 24U);
}

bool inside(std::span<const Vec2> outline, Vec2 at) {
    bool in = false;
    for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
        const Vec2 a = outline[i];
        const Vec2 b = outline[j];
        if ((a.y > at.y) != (b.y > at.y) && at.x < ((b.x - a.x) * (at.y - a.y) / (b.y - a.y)) + a.x) {
            in = !in;
        }
    }
    return in;
}

// How far `at` lies from the inside of `outline` (0 within it).
float apartFrom(std::span<const Vec2> outline, Vec2 at) {
    if (inside(outline, at)) {
        return 0.0f;
    }
    float nearest = std::numeric_limits<float>::max();
    for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
        const Vec2 a = outline[j];
        const Vec2 edge = outline[i] - a;
        const float along = glm::dot(edge, edge) > 0.0f
                                ? std::clamp(glm::dot(at - a, edge) / glm::dot(edge, edge), 0.0f, 1.0f)
                                : 0.0f;
        nearest = std::min(nearest, glm::length(at - (a + (edge * along))));
    }
    return nearest;
}

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return out;
}

} // namespace

core::Result<std::vector<std::string>> parseStillWater(std::string_view text, std::string_view source) {
    const auto root = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return core::makeError("not an object", std::string(source));
    }
    std::vector<std::string> textures;
    if (!root.contains("still")) {
        return textures;
    }
    const auto& still = root.at("still");
    if (!still.is_array()) {
        return core::makeError("\"still\" not an array", std::string(source));
    }
    for (std::size_t i = 0; i < still.size(); ++i) {
        if (!still.at(i).is_string()) {
            return core::makeError("a texture's name", std::format("{}: still[{}]", source, i));
        }
        textures.push_back(lowered(still.at(i).get<std::string>()));
    }
    return textures;
}

std::string poolStone(const data::BlvMap& map, std::string_view water, std::span<const std::string> still) {
    // An edge by its two ends' places, the lesser first (faces meeting at
    // one need not share the vertices).
    using Point = std::array<std::int16_t, 3>;
    using Edge = std::pair<Point, Point>;
    const auto edgesOf = [&map](const data::BlvFace& face) {
        std::vector<Edge> edges;
        const auto& corners = face.vertices;
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto from = corners[i];
            const auto to = corners[(i + 1) % corners.size()];
            if (from >= map.vertices.size() || to >= map.vertices.size()) {
                continue;
            }
            const auto& p = map.vertices[from];
            const auto& q = map.vertices[to];
            const Point a{p.x, p.y, p.z};
            const Point b{q.x, q.y, q.z};
            edges.emplace_back(std::min(a, b), std::max(a, b));
        }
        return edges;
    };
    const auto wanted = lowered(water);
    std::set<Edge> pool;
    for (const auto& face : map.faces) {
        if (lowered(face.texture) == wanted) {
            for (const auto& edge : edgesOf(face)) {
                pool.insert(edge);
            }
        }
    }
    // Each texture by its name of any case: how many faces, the first
    // spelling and where it was first met.
    struct Count {
        std::size_t faces = 0;
        std::size_t first = 0;
        std::string name;
    };
    std::map<std::string, Count> counts;
    for (std::size_t i = 0; i < map.faces.size() && !pool.empty(); ++i) {
        const auto& face = map.faces[i];
        const auto name = lowered(face.texture);
        if (name.empty() || name == wanted || std::ranges::find(still, name) != still.end()) {
            continue;
        }
        const auto edges = edgesOf(face);
        if (std::ranges::none_of(edges, [&pool](const Edge& edge) { return pool.contains(edge); })) {
            continue;
        }
        auto [it, fresh] = counts.try_emplace(name, Count{.faces = 0, .first = i, .name = face.texture});
        ++it->second.faces;
    }
    const Count* best = nullptr;
    for (const auto& [name, count] : counts) {
        if (best == nullptr || count.faces > best->faces ||
            (count.faces == best->faces && count.first < best->first)) {
            best = &count;
        }
    }
    return best != nullptr ? best->name : std::string();
}

void markStillWater(WorldMesh& mesh, std::span<const std::string> textures, const data::BlvMap* map) {
    for (auto& batch : mesh.batches) {
        if (std::ranges::find(textures, lowered(batch.texture)) != textures.end()) {
            batch.water = true;
            if (map != nullptr) {
                batch.bottom = poolStone(*map, batch.texture, textures);
            }
        }
    }
}

std::vector<StillPool> stillPools(const data::BlvMap& map, std::span<const std::string> textures) {
    std::vector<StillPool> pools;
    for (const auto& face : map.faces) {
        if (face.vertices.empty() || std::ranges::find(textures, lowered(face.texture)) == textures.end()) {
            continue;
        }
        Vec3 sum{0.0f};
        float lowest = std::numeric_limits<float>::max();
        std::vector<Vec2> outline;
        for (const auto v : face.vertices) {
            if (v < map.vertices.size()) {
                const auto& p = map.vertices[v];
                const Vec3 at(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z));
                sum += at;
                lowest = std::min(lowest, at.z);
                outline.emplace_back(at.x, at.y);
            }
        }
        if (outline.size() >= 3) {
            float twice = 0.0f;
            for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
                twice += (outline[j].x * outline[i].y) - (outline[i].x * outline[j].y);
            }
            const auto count = static_cast<float>(outline.size());
            pools.push_back({.sector = face.sector,
                             .level = lowest,
                             .middle = sum / count,
                             .outline = std::move(outline),
                             .area = std::abs(twice) / 2.0f});
        }
    }
    return pools;
}

std::vector<StillDrop> stillDrops(std::span<const StillPool> pools, const std::vector<bool>& seen,
                                  double seconds, Vec3 eye, std::size_t most,
                                  std::span<const TrailMark> wakes) {
    // Drops a second for a square unit (one in about 3 seconds in 100 000).
    constexpr double kRate = 3.0e-6;
    constexpr int kTries = 12; // places tried within the outline's box
    std::vector<std::pair<float, StillDrop>> found;
    const auto now = static_cast<std::int64_t>(std::floor(seconds));
    const auto back = static_cast<std::int64_t>(std::ceil(kDropLife));
    for (std::size_t p = 0; p < pools.size(); ++p) {
        const auto& pool = pools[p];
        if (pool.sector >= seen.size() || !seen[pool.sector] || pool.outline.size() < 3) {
            continue;
        }
        const float likely = static_cast<float>(std::min(1.0, kRate * static_cast<double>(pool.area)));
        Vec2 low = pool.outline[0];
        Vec2 high = pool.outline[0];
        for (const auto& corner : pool.outline) {
            low = glm::min(low, corner);
            high = glm::max(high, corner);
        }
        for (std::int64_t second = now - back; second <= now; ++second) {
            const auto key = (static_cast<std::uint64_t>(p) << 40U) ^ static_cast<std::uint64_t>(second);
            if (chance(key, 1) >= likely) {
                continue;
            }
            const auto age = static_cast<float>(seconds - (static_cast<double>(second) + chance(key, 2)));
            if (age < 0.0f || age >= kDropLife) {
                continue;
            }
            for (int t = 0; t < kTries; ++t) {
                const Vec2 at =
                    low + ((high - low) * Vec2(chance(key, 3 + (2 * t)), chance(key, 4 + (2 * t))));
                if (inside(pool.outline, at)) {
                    found.emplace_back(glm::length(Vec3(at, pool.level) - eye),
                                       StillDrop{.place = at, .age = age});
                    break;
                }
            }
        }
    }
    for (const auto& mark : wakes) {
        const auto age = static_cast<float>(seconds - mark.born) + kWakeLead;
        if (age < 0.0f || age >= kWakeLife) {
            continue;
        }
        const Vec2 under(mark.at);
        float strength = 0.0f;
        for (const auto& pool : pools) {
            const float high = mark.at.z - pool.level;
            if (pool.sector >= seen.size() || !seen[pool.sector] || pool.outline.size() < 3 || high < 0.0f ||
                high > kWakeHeight || apartFrom(pool.outline, under) > kWakeReach) {
                continue;
            }
            strength = std::max(strength, 1.0f - (high / kWakeHeight));
        }
        if (strength > 0.0f) {
            found.emplace_back(glm::length(mark.at - eye), StillDrop{.place = under,
                                                                     .age = age,
                                                                     .strength = kWakeStrength * strength,
                                                                     .stirred = true});
        }
    }
    std::ranges::sort(found, {}, &std::pair<float, StillDrop>::first);
    std::vector<StillDrop> drops;
    for (std::size_t i = 0; i < std::min(most, found.size()); ++i) {
        drops.push_back(found[i].second);
    }
    return drops;
}

std::optional<float> mirrorLevel(std::span<const StillPool> pools, const std::vector<bool>& seen, Vec3 eye) {
    std::optional<float> level;
    float nearest = std::numeric_limits<float>::max();
    for (const auto& pool : pools) {
        if (pool.sector >= seen.size() || !seen[pool.sector] || eye.z <= pool.level) {
            continue;
        }
        const float away = glm::length(pool.middle - eye);
        if (away < nearest) {
            nearest = away;
            level = pool.level;
        }
    }
    return level;
}

} // namespace mm6r::assets
