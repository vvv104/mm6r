#include "mm6r/assets/indoor_mesh.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <optional>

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

} // namespace

WorldMesh buildIndoorMesh(const data::BlvMap& map, const data::DlvMap* state,
                          const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    return buildIndoorMesh(map, data::startingVertexPositions(map, state), textureSize, animations);
}

WorldMesh buildIndoorMesh(const data::BlvMap& map, std::span<const Vec3> positions,
                          const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations,
                          std::span<const TextureShift> planar) {
    MeshBuilder builder(textureSize);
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
        const float darkness =
            face.sector < map.sectors.size() ? static_cast<float>(map.sectors[face.sector].darkness) : 0.0f;
        builder.addFacePolygon(faceIndex, map.faces.size(), face.texture, corners, darkness, face.sector);
    }
    return builder.finish(animations);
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
        if (!size || placed.batch >= mesh.batches.size() || placed.count != face.vertices.size()) {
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
        auto& vertices = mesh.batches[placed.batch].vertices;
        for (std::size_t i = 0; i < corners.size() && placed.first + i < vertices.size(); ++i) {
            auto& vertex = vertices[placed.first + i];
            vertex.x = corners[i].position.x;
            vertex.y = corners[i].position.y;
            vertex.z = corners[i].position.z;
            vertex.u = corners[i].u;
            vertex.v = corners[i].v;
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
