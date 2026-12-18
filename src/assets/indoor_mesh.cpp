#include "mm6r/assets/indoor_mesh.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include "mesh_builder.h"

namespace mm6r::assets {

namespace {

// The texture coordinate a face's stored vertices give as a linear function
// over its plane: value(p) = value0 + gradient . (p - origin).
struct PlanarMap {
    Vec3 origin{0.0f};
    float value0 = 0.0f;
    Vec3 gradient{0.0f};

    [[nodiscard]] float at(Vec3 point) const { return value0 + glm::dot(gradient, point - origin); }
};

PlanarMap fitPlane(const data::BlvMap& map, const data::BlvFace& face, std::span<const std::int16_t> values) {
    const auto point = [&map, &face](std::size_t i) {
        const auto& v = map.vertices[face.vertices[i]];
        return Vec3(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
    };
    // The two vertices that span the largest triangle with the first.
    const Vec3 origin = point(0);
    std::size_t a = 1;
    std::size_t b = 2;
    float best = -1.0f;
    for (std::size_t i = 1; i < face.vertices.size(); ++i) {
        for (std::size_t j = i + 1; j < face.vertices.size(); ++j) {
            const float area = glm::length(glm::cross(point(i) - origin, point(j) - origin));
            if (area > best) {
                best = area;
                a = i;
                b = j;
            }
        }
    }
    const Vec3 e1 = point(a) - origin;
    const Vec3 e2 = point(b) - origin;
    const auto d1 = static_cast<float>(values[a] - values[0]);
    const auto d2 = static_cast<float>(values[b] - values[0]);
    // gradient = alpha e1 + beta e2 with gradient . e1 = d1 and gradient . e2 = d2.
    const float e11 = glm::dot(e1, e1);
    const float e12 = glm::dot(e1, e2);
    const float e22 = glm::dot(e2, e2);
    const float det = (e11 * e22) - (e12 * e12);
    PlanarMap result{.origin = origin, .value0 = static_cast<float>(values[0]), .gradient = Vec3(0.0f)};
    if (std::abs(det) > 0.0f) {
        const float alpha = ((d1 * e22) - (d2 * e12)) / det;
        const float beta = ((d2 * e11) - (d1 * e12)) / det;
        result.gradient = (e1 * alpha) + (e2 * beta);
    }
    return result;
}

// Inserts `points` into the outline `corners` (in its order), each at its
// vertex, its texture taken along its edge, and adds the middle of the
// corners as the last; nothing if there are none.
void insertEdgePoints(std::span<const EdgePoint> points, std::span<const Vec3> positions,
                      std::vector<MeshBuilder::Corner>& corners) {
    if (points.empty()) {
        return;
    }
    MeshBuilder::Corner middle;
    for (const auto& corner : corners) {
        middle.position += corner.position;
        middle.u += corner.u;
        middle.v += corner.v;
    }
    const auto n = static_cast<float>(corners.size());
    middle.position /= n;
    middle.u /= n;
    middle.v /= n;
    std::vector<MeshBuilder::Corner> outline;
    outline.reserve(corners.size() + points.size() + 1);
    std::size_t next = 0;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        outline.push_back(corners[i]);
        const auto& from = corners[i];
        const auto& to = corners[(i + 1) % corners.size()];
        for (; next < points.size() && points[next].after == i; ++next) {
            const float t = points[next].along;
            outline.push_back({.position = positions[points[next].vertex],
                               .u = from.u + ((to.u - from.u) * t),
                               .v = from.v + ((to.v - from.v) * t)});
        }
    }
    outline.push_back(middle);
    corners = std::move(outline);
}

// The corners of a drawn face: its vertices at `positions`, its texture by
// its stored coordinates, or by its plane at the vertices minus `shift`.
void faceCorners(const data::BlvMap& map, const data::BlvFace& face, std::span<const Vec3> positions,
                 const Vec3* shift, IVec2 size, std::vector<MeshBuilder::Corner>& corners) {
    float deltaU = 0.0f;
    float deltaV = 0.0f;
    if (face.extra < map.faceExtras.size()) {
        deltaU = static_cast<float>(map.faceExtras[face.extra].textureDeltaU);
        deltaV = static_cast<float>(map.faceExtras[face.extra].textureDeltaV);
    }
    corners.clear();
    if (shift != nullptr) {
        const PlanarMap u = fitPlane(map, face, face.textureU);
        const PlanarMap v = fitPlane(map, face, face.textureV);
        for (const auto id : face.vertices) {
            const Vec3 at = positions[id] - *shift;
            corners.push_back({.position = positions[id],
                               .u = (u.at(at) + deltaU) / static_cast<float>(size.x),
                               .v = (v.at(at) + deltaV) / static_cast<float>(size.y)});
        }
        return;
    }
    for (std::size_t i = 0; i < face.vertices.size(); ++i) {
        corners.push_back(
            {.position = positions[face.vertices[i]],
             .u = (static_cast<float>(face.textureU[i]) + deltaU) / static_cast<float>(size.x),
             .v = (static_cast<float>(face.textureV[i]) + deltaV) / static_cast<float>(size.y)});
    }
}

// Whether a face is drawn (and so may crack against its neighbours).
bool drawn(const data::BlvFace& face) {
    return face.vertices.size() >= 3 && !face.portal() && !face.invisible();
}

} // namespace

std::vector<std::vector<EdgePoint>> edgePoints(const data::BlvMap& map, std::span<const Vec3> positions,
                                               const data::DlvMap* doors) {
    // Nearer than this to an edge a vertex is on it (the map's coordinates
    // are whole); nearer than this to its ends it is one of them.
    constexpr float kOnEdge = 1.5f;
    constexpr float kAtEnd = 1.0f;
    constexpr float kCell = 256.0f;
    std::vector<std::vector<EdgePoint>> result(map.faces.size());
    std::vector<bool> moves(map.vertices.size(), false);
    std::vector<bool> moved(map.faces.size(), false);
    if (doors != nullptr) {
        for (const auto& door : doors->doors) {
            for (const auto v : door.vertices) {
                if (v < moves.size()) {
                    moves[v] = true;
                }
            }
            for (const auto f : door.faces) {
                if (f < moved.size()) {
                    moved[f] = true;
                }
            }
        }
    }
    // Per vertex, its neighbours along the outlines of the drawn faces it is in.
    std::vector<std::vector<std::pair<std::size_t, u16>>> neighbours(map.vertices.size());
    for (std::size_t f = 0; f < map.faces.size(); ++f) {
        const auto& face = map.faces[f];
        if (!drawn(face)) {
            continue;
        }
        const std::size_t n = face.vertices.size();
        for (std::size_t i = 0; i < n; ++i) {
            const auto v = face.vertices[i];
            if (v >= neighbours.size() || face.vertices[(i + 1) % n] >= positions.size() ||
                face.vertices[(i + n - 1) % n] >= positions.size()) {
                continue;
            }
            neighbours[v].emplace_back(f, face.vertices[(i + 1) % n]);
            neighbours[v].emplace_back(f, face.vertices[(i + n - 1) % n]);
        }
    }
    const auto cellOf = [](float c) { return static_cast<int>(std::floor(c / kCell)); };
    std::map<std::pair<int, int>, std::vector<u16>> grid;
    for (std::size_t v = 0; v < neighbours.size() && v < positions.size(); ++v) {
        if (!neighbours[v].empty() && !moves[v]) {
            grid[{cellOf(positions[v].x), cellOf(positions[v].y)}].push_back(static_cast<u16>(v));
        }
    }
    const auto lineDistance = [](Vec3 point, Vec3 from, Vec3 direction) {
        return glm::length((point - from) - (direction * glm::dot(point - from, direction)));
    };
    for (std::size_t f = 0; f < map.faces.size(); ++f) {
        const auto& face = map.faces[f];
        if (!drawn(face) || moved[f]) {
            continue;
        }
        const std::size_t n = face.vertices.size();
        for (std::size_t i = 0; i < n; ++i) {
            const auto a = face.vertices[i];
            const auto b = face.vertices[(i + 1) % n];
            if (a >= positions.size() || b >= positions.size()) {
                continue;
            }
            const Vec3 from = positions[a];
            const Vec3 to = positions[b];
            const float length = glm::length(to - from);
            if (length <= 2.0f * kAtEnd) {
                continue;
            }
            const Vec3 direction = (to - from) / length;
            std::vector<EdgePoint> found;
            for (int cx = cellOf(std::min(from.x, to.x) - kOnEdge);
                 cx <= cellOf(std::max(from.x, to.x) + kOnEdge); ++cx) {
                for (int cy = cellOf(std::min(from.y, to.y) - kOnEdge);
                     cy <= cellOf(std::max(from.y, to.y) + kOnEdge); ++cy) {
                    const auto cell = grid.find({cx, cy});
                    if (cell == grid.end()) {
                        continue;
                    }
                    for (const auto v : cell->second) {
                        if (std::ranges::find(face.vertices, v) != face.vertices.end()) {
                            continue;
                        }
                        const Vec3 point = positions[v];
                        const float along = glm::dot(point - from, direction);
                        if (along < kAtEnd || along > length - kAtEnd ||
                            lineDistance(point, from, direction) > kOnEdge) {
                            continue;
                        }
                        // A face of its own runs on along the edge from it.
                        const bool runsAlong = std::ranges::any_of(neighbours[v], [&](const auto& next) {
                            const Vec3 other = positions[next.second];
                            return next.first != f && glm::length(other - point) > kAtEnd &&
                                   lineDistance(other, from, direction) <= kOnEdge;
                        });
                        // The same place once (vertices stored twice).
                        const bool again = std::ranges::any_of(found, [&](const EdgePoint& p) {
                            return glm::length(positions[p.vertex] - point) < kAtEnd;
                        });
                        if (runsAlong && !again) {
                            found.push_back(
                                {.after = static_cast<u32>(i), .vertex = v, .along = along / length});
                        }
                    }
                }
            }
            std::ranges::sort(found, {}, &EdgePoint::along);
            result[f].insert(result[f].end(), found.begin(), found.end());
        }
    }
    return result;
}

WorldMesh buildIndoorMesh(const data::BlvMap& map, const data::DlvMap* state,
                          const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    return buildIndoorMesh(map, data::startingVertexPositions(map, state), textureSize, animations, {},
                           state);
}

WorldMesh buildIndoorMesh(const data::BlvMap& map, std::span<const Vec3> positions,
                          const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations,
                          std::span<const TextureShift> planar, const data::DlvMap* doors,
                          const std::vector<std::vector<EdgePoint>>* known) {
    MeshBuilder builder(textureSize);
    auto points =
        known != nullptr && known->size() == map.faces.size() ? *known : edgePoints(map, positions, doors);
    std::vector<std::optional<Vec3>> shiftOf(map.faces.size());
    for (const auto& entry : planar) {
        if (entry.face < shiftOf.size()) {
            shiftOf[entry.face] = entry.shift;
        }
    }

    // Faces in ascending sector order, so that every batch groups its
    // indices by sector.
    std::vector<std::size_t> order(map.faces.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, {}, [&map](std::size_t f) { return map.faces[f].sector; });

    std::vector<Vec3> outline;
    std::vector<MeshBuilder::Corner> corners;
    for (const std::size_t faceIndex : order) {
        const auto& face = map.faces[faceIndex];
        if (face.vertices.size() < 3) {
            continue;
        }
        if (face.portal()) {
            outline.clear();
            for (const auto id : face.vertices) {
                outline.push_back(positions[id]);
            }
            builder.addPortal(outline);
            continue;
        }
        if (face.invisible()) {
            outline.clear();
            for (const auto id : face.vertices) {
                outline.push_back(positions[id]);
            }
            builder.addInvisible(outline);
            continue;
        }
        const auto size = builder.textureSize(face.texture);
        if (!size) {
            continue;
        }
        const auto& shift = shiftOf[faceIndex];
        faceCorners(map, face, positions, shift ? &*shift : nullptr, *size, corners);
        insertEdgePoints(points[faceIndex], positions, corners);
        const float darkness =
            face.sector < map.sectors.size() ? static_cast<float>(map.sectors[face.sector].darkness) : 0.0f;
        constexpr float kFixed = 65536.0f; // the plane's normal is 16.16
        const Vec4 facing(
            static_cast<float>(face.normal[0]) / kFixed, static_cast<float>(face.normal[1]) / kFixed,
            static_cast<float>(face.normal[2]) / kFixed, static_cast<float>(face.sector) + 1.0f);
        builder.addFacePolygon(faceIndex, map.faces.size(), face.texture, corners, darkness, face.sector,
                               !points[faceIndex].empty(), facing);
    }
    auto mesh = builder.finish(animations);
    mesh.edgePoints = std::move(points);
    return mesh;
}

std::vector<std::size_t> moveIndoorFaces(WorldMesh& mesh, const data::BlvMap& map,
                                         std::span<const Vec3> positions, std::span<const std::size_t> faces,
                                         std::span<const TextureShift> planar,
                                         const TextureSizeLookup& textureSize) {
    std::vector<std::size_t> changed;
    std::vector<MeshBuilder::Corner> corners;
    for (const std::size_t f : faces) {
        if (f >= mesh.faces.size() || f >= map.faces.size() ||
            mesh.faces[f].batch == FaceVertices::kNotDrawn) {
            continue;
        }
        const FaceVertices& placed = mesh.faces[f];
        const auto& face = map.faces[f];
        const auto size = textureSize(face.texture);
        const std::span<const EdgePoint> points = f < mesh.edgePoints.size()
                                                      ? std::span<const EdgePoint>(mesh.edgePoints[f])
                                                      : std::span<const EdgePoint>{};
        const std::size_t count = face.vertices.size() + (points.empty() ? 0 : points.size() + 1);
        if (!size || placed.batch >= mesh.batches.size() || placed.count != count) {
            continue;
        }
        const Vec3* shift = nullptr;
        for (const auto& entry : planar) {
            if (entry.face == f) {
                shift = &entry.shift;
                break;
            }
        }
        faceCorners(map, face, positions, shift, *size, corners);
        insertEdgePoints(points, positions, corners);
        auto& vertices = mesh.batches[placed.batch].vertices;
        WorldVertex range;
        keepTextureRange(range, corners);
        for (std::size_t i = 0; i < corners.size() && placed.first + i < vertices.size(); ++i) {
            auto& vertex = vertices[placed.first + i];
            vertex.x = corners[i].position.x;
            vertex.y = corners[i].position.y;
            vertex.z = corners[i].position.z;
            vertex.u = corners[i].u;
            vertex.v = corners[i].v;
            vertex.uMin = range.uMin;
            vertex.vMin = range.vMin;
            vertex.uMax = range.uMax;
            vertex.vMax = range.vMax;
        }
        if (std::ranges::find(changed, placed.batch) == changed.end()) {
            changed.push_back(placed.batch);
        }
    }
    return changed;
}

std::size_t animationFrameAt(std::span<const data::TextureFrame> animation, double seconds) {
    const auto units = static_cast<std::int64_t>(std::floor(seconds * kFrameTimeUnitsPerSecond));
    return data::frameAt(animation, units);
}

} // namespace mm6r::assets
