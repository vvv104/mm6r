#include "mm6r/render/portal_visibility.h"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <deque>
#include <span>

namespace mm6r::render {

namespace {

constexpr float kFixedOne = 65536.0f;

// A vertex where moving faces have it (`vertices`), else where it is stored.
Vec3 position(const data::BlvMap& map, std::span<const Vec3> vertices, std::uint16_t vertex) {
    if (vertex < vertices.size()) {
        return vertices[vertex];
    }
    const auto& v = map.vertices[vertex];
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

// Even-odd test of (x, y) against the face polygon projected on the ground.
bool insideOnGround(const data::BlvMap& map, std::span<const Vec3> vertices, const data::BlvFace& face,
                    float x, float y) {
    bool inside = false;
    const std::size_t n = face.vertices.size();
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const Vec3 a = position(map, vertices, face.vertices[i]);
        const Vec3 b = position(map, vertices, face.vertices[j]);
        if ((a.y > y) != (b.y > y)) {
            const float crossX = a.x + ((y - a.y) * (b.x - a.x) / (b.y - a.y));
            if (x < crossX) {
                inside = !inside;
            }
        }
    }
    return inside;
}

// Height of the face plane at (x, y); nullopt for a vertical face.
std::optional<float> planeHeight(const data::BlvFace& face, float x, float y) {
    if (face.normal[2] == 0) {
        return std::nullopt;
    }
    const auto nx = static_cast<float>(face.normal[0]);
    const auto ny = static_cast<float>(face.normal[1]);
    const auto nz = static_cast<float>(face.normal[2]);
    return -((nx * x) + (ny * y) + static_cast<float>(face.distance)) / nz;
}

bool inBox(const data::BlvBox& box, Vec3 p, float below) {
    const Vec3 low(static_cast<float>(box.minX), static_cast<float>(box.minY),
                   static_cast<float>(box.minZ) - below);
    const Vec3 high(static_cast<float>(box.maxX), static_cast<float>(box.maxY), static_cast<float>(box.maxZ));
    return glm::all(glm::greaterThanEqual(p, low)) && glm::all(glm::lessThanEqual(p, high));
}

// Rectangle in normalized device coordinates.
struct Rect {
    glm::vec2 min{-1.0f};
    glm::vec2 max{1.0f};

    [[nodiscard]] bool empty() const { return min.x >= max.x || min.y >= max.y; }
    [[nodiscard]] bool contains(const Rect& other) const {
        return other.min.x >= min.x && other.min.y >= min.y && other.max.x <= max.x && other.max.y <= max.y;
    }
};

Rect intersect(const Rect& a, const Rect& b) {
    return {.min = glm::max(a.min, b.min), .max = glm::min(a.max, b.max)};
}

Rect unite(const Rect& a, const Rect& b) {
    return {.min = glm::min(a.min, b.min), .max = glm::max(a.max, b.max)};
}

// Screen rectangle of a polygon given in clip space, after clipping it to
// w >= `nearW`; empty if nothing of it is in front of the camera.
Rect screenRect(std::span<const glm::vec4> polygon, float nearW) {
    Rect rect{.min = glm::vec2(1.0f), .max = glm::vec2(-1.0f)};
    bool any = false;
    const auto add = [&](const glm::vec4& p) {
        const glm::vec2 ndc(p.x / p.w, p.y / p.w);
        rect.min = any ? glm::min(rect.min, ndc) : ndc;
        rect.max = any ? glm::max(rect.max, ndc) : ndc;
        any = true;
    };
    const std::size_t n = polygon.size();
    for (std::size_t i = 0; i < n; ++i) {
        const glm::vec4& a = polygon[i];
        const glm::vec4& b = polygon[(i + 1) % n];
        if (a.w >= nearW) {
            add(a);
        }
        if ((a.w >= nearW) != (b.w >= nearW)) {
            add(a + ((b - a) * ((nearW - a.w) / (b.w - a.w))));
        }
    }
    return any ? rect : Rect{.min = glm::vec2(1.0f), .max = glm::vec2(-1.0f)};
}

// Whether the camera is in the plane of the portal, within its box: it then
// sees through the whole of it whatever the projection says.
bool standsIn(const data::BlvMap& map, std::span<const Vec3> vertices, const data::BlvFace& portal, Vec3 eye,
              float margin) {
    const float distance =
        ((static_cast<float>(portal.normal[0]) * eye.x) + (static_cast<float>(portal.normal[1]) * eye.y) +
         (static_cast<float>(portal.normal[2]) * eye.z) + static_cast<float>(portal.distance)) /
        kFixedOne;
    if (std::abs(distance) > margin) {
        return false;
    }
    Vec3 low(position(map, vertices, portal.vertices[0]));
    Vec3 high(low);
    for (const auto vertex : portal.vertices) {
        low = glm::min(low, position(map, vertices, vertex));
        high = glm::max(high, position(map, vertices, vertex));
    }
    return glm::all(glm::greaterThanEqual(eye, low - margin)) &&
           glm::all(glm::lessThanEqual(eye, high + margin));
}

// The screen rectangle each sector is seen through from `camera` in sector
// `start` (empty: not seen); the whole screen for `start`.
std::vector<Rect> reachedRects(const data::BlvMap& map, const Camera& camera, float aspect, std::size_t start,
                               std::span<const Vec3> vertices) {
    std::vector<Rect> reached(map.sectors.size(), Rect{.min = glm::vec2(1.0f), .max = glm::vec2(-1.0f)});
    if (start >= map.sectors.size()) {
        return reached;
    }
    const glm::mat4 viewProjection = camera.projection(aspect, true) * camera.view();
    // A sector is looked through again only when it is reached with a wider
    // rectangle than before.
    std::deque<std::pair<std::size_t, Rect>> queue{{start, Rect{}}};
    reached[start] = Rect{};

    // Bounded in case rectangles keep widening by tiny steps.
    std::size_t budget = 64 * map.sectors.size();
    std::vector<glm::vec4> clip;
    while (!queue.empty() && budget-- > 0) {
        const auto [sector, rect] = queue.front();
        queue.pop_front();
        for (const auto id : map.sectors[sector].portals) {
            if (id >= map.faces.size()) {
                continue;
            }
            const auto& portal = map.faces[id];
            if (portal.vertices.size() < 3) {
                continue;
            }
            const auto other =
                static_cast<std::size_t>(portal.sector == sector ? portal.backSector : portal.sector);
            if (other == sector || other >= map.sectors.size()) {
                continue;
            }
            Rect through = rect;
            if (!standsIn(map, vertices, portal, camera.position, 2.0f * camera.nearPlane)) {
                clip.clear();
                for (const auto vertex : portal.vertices) {
                    clip.push_back(viewProjection * glm::vec4(position(map, vertices, vertex), 1.0f));
                }
                through = intersect(rect, screenRect(clip, camera.nearPlane));
            }
            if (through.empty()) {
                continue;
            }
            if (!reached[other].empty() && reached[other].contains(through)) {
                continue;
            }
            reached[other] = reached[other].empty() ? through : unite(reached[other], through);
            queue.emplace_back(other, reached[other]);
        }
    }
    return reached;
}

} // namespace

std::optional<std::size_t> findSector(const data::BlvMap& map, Vec3 point, std::span<const Vec3> vertices) {
    // The floors under the point in the sectors whose box holds it; one is
    // taken whatever its height, of more the nearest at or below the point,
    // never one above it (read from the exe, 0x48c728..0x48c835).
    std::vector<std::pair<std::size_t, float>> floors;
    for (std::size_t s = 1; s < map.sectors.size(); ++s) {
        const auto& sector = map.sectors[s];
        if (!inBox(sector.bounds, point, kFloorTolerance)) {
            continue;
        }
        for (const auto& list : {std::span(sector.floors), std::span(sector.fluids)}) {
            for (const auto id : list) {
                if (id >= map.faces.size()) {
                    continue;
                }
                const auto& face = map.faces[id];
                if (face.portal() || face.vertices.size() < 3 ||
                    !insideOnGround(map, vertices, face, point.x, point.y)) {
                    continue;
                }
                if (const auto height = planeHeight(face, point.x, point.y)) {
                    floors.emplace_back(s, *height);
                }
            }
        }
    }
    if (floors.size() == 1) {
        return floors.front().first;
    }
    std::optional<std::size_t> best;
    float nearest = 0.0f;
    for (const auto& [sector, height] : floors) {
        if (const float below = point.z - height; below >= 0.0f && (!best || below < nearest)) {
            best = sector;
            nearest = below;
        }
    }
    return best;
}

std::vector<bool> visibleSectors(const data::BlvMap& map, const Camera& camera, float aspect,
                                 std::size_t start, std::span<const Vec3> vertices) {
    const auto reached = reachedRects(map, camera, aspect, start, vertices);
    std::vector<bool> seen(map.sectors.size(), false);
    for (std::size_t s = 0; s < reached.size(); ++s) {
        seen[s] = !reached[s].empty();
    }
    return seen;
}

std::vector<bool> facesOnScreen(const data::BlvMap& map, const Camera& camera, float aspect,
                                std::size_t start, std::span<const Vec3> vertices) {
    const auto reached = reachedRects(map, camera, aspect, start, vertices);
    const glm::mat4 viewProjection = camera.projection(aspect, true) * camera.view();
    const Vec3 eye = camera.position;
    std::vector<bool> shown(map.faces.size(), false);
    std::vector<glm::vec4> clip;
    for (std::size_t f = 0; f < map.faces.size(); ++f) {
        const auto& face = map.faces[f];
        if (face.portal() || face.vertices.size() < 3) {
            continue;
        }
        const float side = (static_cast<float>(face.normal[0]) * eye.x) +
                           (static_cast<float>(face.normal[1]) * eye.y) +
                           (static_cast<float>(face.normal[2]) * eye.z) + static_cast<float>(face.distance);
        if (side <= 0.0f) {
            continue;
        }
        Rect through{.min = glm::vec2(1.0f), .max = glm::vec2(-1.0f)};
        for (const auto sector :
             {static_cast<std::size_t>(face.sector), static_cast<std::size_t>(face.backSector)}) {
            if (sector < reached.size() && !reached[sector].empty()) {
                through = through.empty() ? reached[sector] : unite(through, reached[sector]);
            }
        }
        if (through.empty()) {
            continue;
        }
        clip.clear();
        for (const auto vertex : face.vertices) {
            clip.push_back(viewProjection * glm::vec4(position(map, vertices, vertex), 1.0f));
        }
        shown[f] = !intersect(through, screenRect(clip, camera.nearPlane)).empty();
    }
    return shown;
}

std::vector<IndexRun> visibleRuns(std::span<const assets::SectorRange> ranges,
                                  const std::vector<bool>& sectors, bool lines) {
    std::vector<IndexRun> runs;
    for (const auto& range : ranges) {
        if (!sectors.empty() && (range.sector >= sectors.size() || !sectors[range.sector])) {
            continue;
        }
        const u32 first = lines ? range.firstLine : range.firstIndex;
        const u32 count = lines ? range.lineCount : range.indexCount;
        if (count == 0) {
            continue;
        }
        if (!runs.empty() && runs.back().first + runs.back().count == first) {
            runs.back().count += count;
        } else {
            runs.push_back({.first = first, .count = count});
        }
    }
    return runs;
}

} // namespace mm6r::render
