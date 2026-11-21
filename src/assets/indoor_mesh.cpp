#include "mm6r/assets/indoor_mesh.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numeric>

namespace mm6r::assets {

namespace {

constexpr std::uint16_t kDoorOpen = 2;
constexpr float kFixedOne = 65536.0f;

// Vertex positions with the doors that start open moved to their open place.
std::vector<Vec3> vertexPositions(const data::BlvMap& map, const data::DlvMap* state) {
    std::vector<Vec3> positions;
    positions.reserve(map.vertices.size());
    for (const auto& v : map.vertices) {
        positions.emplace_back(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
    }
    if (state == nullptr) {
        return positions;
    }
    for (const auto& door : state->doors) {
        if (door.state != kDoorOpen || door.xOffsets.size() != door.vertices.size()) {
            continue;
        }
        const auto length = static_cast<float>(door.moveLength);
        const Vec3 shift(static_cast<float>(door.direction[0]) / kFixedOne * length,
                         static_cast<float>(door.direction[1]) / kFixedOne * length,
                         static_cast<float>(door.direction[2]) / kFixedOne * length);
        for (std::size_t i = 0; i < door.vertices.size(); ++i) {
            const auto id = door.vertices[i];
            if (id < positions.size()) {
                positions[id] =
                    Vec3(static_cast<float>(door.xOffsets[i]), static_cast<float>(door.yOffsets[i]),
                         static_cast<float>(door.zOffsets[i])) +
                    shift;
            }
        }
    }
    return positions;
}

// Frames of the animation that starts with `texture`, without the frames
// whose texture does not exist; empty if no animation starts with it.
std::vector<data::TextureFrame> animationFrames(const data::TextureFrameTable& table,
                                                std::string_view texture,
                                                const TextureSizeLookup& textureSize) {
    std::vector<data::TextureFrame> frames;
    const auto first = table.findAnimation(texture);
    if (!first) {
        return frames;
    }
    for (const auto& frame : table.animation(*first)) {
        if (textureSize(frame.texture)) {
            frames.push_back(frame);
        }
    }
    return frames;
}

} // namespace

IndoorMesh buildIndoorMesh(const data::BlvMap& map, const data::DlvMap* state,
                           const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    const auto positions = vertexPositions(map, state);
    std::map<std::string, MeshBatch> batches;
    std::map<std::string, std::optional<IVec2>> sizes;

    IndoorMesh mesh;
    mesh.boundsMin = Vec3(std::numeric_limits<float>::max());
    mesh.boundsMax = Vec3(std::numeric_limits<float>::lowest());
    bool any = false;

    // Faces in ascending sector order, so that every batch groups its
    // indices by sector.
    std::vector<std::size_t> order(map.faces.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, {}, [&map](std::size_t f) { return map.faces[f].sector; });

    for (const std::size_t faceIndex : order) {
        const auto& face = map.faces[faceIndex];
        if (face.vertices.size() < 3) {
            continue;
        }
        if (face.portal()) {
            for (std::size_t i = 0; i < face.vertices.size(); ++i) {
                mesh.portalLines.push_back(positions[face.vertices[i]]);
                mesh.portalLines.push_back(positions[face.vertices[(i + 1) % face.vertices.size()]]);
            }
            continue;
        }
        auto [sizeIt, fresh] = sizes.try_emplace(face.texture);
        if (fresh) {
            sizeIt->second = textureSize(face.texture);
        }
        if (!sizeIt->second || sizeIt->second->x <= 0 || sizeIt->second->y <= 0) {
            continue;
        }
        const auto width = static_cast<float>(sizeIt->second->x);
        const auto height = static_cast<float>(sizeIt->second->y);
        float deltaU = 0.0f;
        float deltaV = 0.0f;
        if (face.extra < map.faceExtras.size()) {
            deltaU = static_cast<float>(map.faceExtras[face.extra].textureDeltaU);
            deltaV = static_cast<float>(map.faceExtras[face.extra].textureDeltaV);
        }

        const float darkness =
            face.sector < map.sectors.size() ? static_cast<float>(map.sectors[face.sector].darkness) : 0.0f;
        MeshBatch& batch = batches[face.texture];
        batch.texture = face.texture;
        if (batch.sectors.empty() || batch.sectors.back().sector != face.sector) {
            batch.sectors.push_back({.sector = face.sector,
                                     .firstIndex = static_cast<u32>(batch.indices.size()),
                                     .indexCount = 0,
                                     .firstLine = static_cast<u32>(batch.lines.size()),
                                     .lineCount = 0});
        }
        const auto first = static_cast<u32>(batch.vertices.size());
        const auto count = static_cast<u32>(face.vertices.size());
        for (std::size_t i = 0; i < face.vertices.size(); ++i) {
            const Vec3 p = positions[face.vertices[i]];
            batch.vertices.push_back({.x = p.x,
                                      .y = p.y,
                                      .z = p.z,
                                      .u = (static_cast<float>(face.textureU[i]) + deltaU) / width,
                                      .v = (static_cast<float>(face.textureV[i]) + deltaV) / height,
                                      .darkness = darkness});
            mesh.boundsMin = glm::min(mesh.boundsMin, p);
            mesh.boundsMax = glm::max(mesh.boundsMax, p);
            any = true;
        }
        for (u32 i = 1; i + 1 < count; ++i) {
            batch.indices.insert(batch.indices.end(), {first, first + i, first + i + 1});
        }
        for (u32 i = 0; i < count; ++i) {
            batch.lines.insert(batch.lines.end(), {first + i, first + ((i + 1) % count)});
        }
        SectorRange& range = batch.sectors.back();
        range.indexCount = static_cast<u32>(batch.indices.size()) - range.firstIndex;
        range.lineCount = static_cast<u32>(batch.lines.size()) - range.firstLine;
    }

    if (!any) {
        mesh.boundsMin = Vec3(0.0f);
        mesh.boundsMax = Vec3(0.0f);
    }
    mesh.batches.reserve(batches.size());
    for (auto& [name, batch] : batches) {
        if (animations != nullptr) {
            batch.animation = animationFrames(*animations, name, textureSize);
        }
        mesh.batches.push_back(std::move(batch));
    }
    return mesh;
}

std::size_t animationFrameAt(std::span<const data::TextureFrame> animation, double seconds) {
    const auto units = static_cast<std::int64_t>(std::floor(seconds * kFrameTimeUnitsPerSecond));
    return data::frameAt(animation, units);
}

} // namespace mm6r::assets
