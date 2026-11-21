#include "mm6r/assets/indoor_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>

#include "mesh_builder.h"

namespace mm6r::assets {

WorldMesh buildIndoorMesh(const data::BlvMap& map, const data::DlvMap* state,
                          const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    return buildIndoorMesh(map, data::startingVertexPositions(map, state), textureSize, animations);
}

WorldMesh buildIndoorMesh(const data::BlvMap& map, std::span<const Vec3> positions,
                          const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    MeshBuilder builder(textureSize);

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
        float deltaU = 0.0f;
        float deltaV = 0.0f;
        if (face.extra < map.faceExtras.size()) {
            deltaU = static_cast<float>(map.faceExtras[face.extra].textureDeltaU);
            deltaV = static_cast<float>(map.faceExtras[face.extra].textureDeltaV);
        }
        corners.clear();
        for (std::size_t i = 0; i < face.vertices.size(); ++i) {
            corners.push_back(
                {.position = positions[face.vertices[i]],
                 .u = (static_cast<float>(face.textureU[i]) + deltaU) / static_cast<float>(size->x),
                 .v = (static_cast<float>(face.textureV[i]) + deltaV) / static_cast<float>(size->y)});
        }
        const float darkness =
            face.sector < map.sectors.size() ? static_cast<float>(map.sectors[face.sector].darkness) : 0.0f;
        builder.addPolygon(face.texture, corners, darkness, face.sector);
    }
    return builder.finish(animations);
}

std::size_t animationFrameAt(std::span<const data::TextureFrame> animation, double seconds) {
    const auto units = static_cast<std::int64_t>(std::floor(seconds * kFrameTimeUnitsPerSecond));
    return data::frameAt(animation, units);
}

} // namespace mm6r::assets
