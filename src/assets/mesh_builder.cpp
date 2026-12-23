#include "mesh_builder.h"

#include <glm/common.hpp>

#include <limits>

namespace mm6r::assets {

namespace {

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

MeshBuilder::MeshBuilder(const TextureSizeLookup& textureSize) : m_lookup(textureSize) {
    m_mesh.boundsMin = Vec3(std::numeric_limits<float>::max());
    m_mesh.boundsMax = Vec3(std::numeric_limits<float>::lowest());
}

std::optional<IVec2> MeshBuilder::textureSize(const std::string& texture) {
    auto [it, fresh] = m_sizes.try_emplace(texture);
    if (fresh) {
        it->second = m_lookup(texture);
        if (it->second && (it->second->x <= 0 || it->second->y <= 0)) {
            it->second.reset();
        }
    }
    return it->second;
}

void MeshBuilder::grow(Vec3 point) {
    m_mesh.boundsMin = glm::min(m_mesh.boundsMin, point);
    m_mesh.boundsMax = glm::max(m_mesh.boundsMax, point);
    m_any = true;
}

void MeshBuilder::addPolygon(const std::string& texture, std::span<const Corner> corners, float darkness,
                             u16 sector, PolygonStyle style, bool centred, Vec4 facing) {
    if (corners.size() < 3) {
        return;
    }
    MeshBatch& batch = m_batches[{style.layer, texture, style.colorKey, style.water, style.terrain}];
    batch.texture = texture;
    batch.layer = style.layer;
    batch.colorKey = style.colorKey;
    batch.water = style.water;
    batch.terrain = style.terrain;
    if (batch.sectors.empty() || batch.sectors.back().sector != sector) {
        batch.sectors.push_back({.sector = sector,
                                 .firstIndex = static_cast<u32>(batch.indices.size()),
                                 .indexCount = 0,
                                 .firstLine = static_cast<u32>(batch.lines.size()),
                                 .lineCount = 0});
    }
    const auto first = static_cast<u32>(batch.vertices.size());
    const auto count = static_cast<u32>(corners.size());
    // The terrain's tiles run on into one another across the cells but a
    // shore's, whose transparent edge would show through at the next, and
    // one beside another tile.
    WorldVertex kept;
    if (!style.water && (!style.terrain || style.colorKey || style.held)) {
        keepTextureRange(kept, corners);
    }
    for (const auto& corner : corners) {
        const bool own = corner.normal != Vec3(0.0f);
        batch.vertices.push_back({.x = corner.position.x,
                                  .y = corner.position.y,
                                  .z = corner.position.z,
                                  .u = corner.u,
                                  .v = corner.v,
                                  .darkness = darkness,
                                  .nx = own ? corner.normal.x : facing.x,
                                  .ny = own ? corner.normal.y : facing.y,
                                  .nz = own ? corner.normal.z : facing.z,
                                  .sector = facing.w,
                                  .uMin = kept.uMin,
                                  .vMin = kept.vMin,
                                  .uMax = kept.uMax,
                                  .vMax = kept.vMax});
        grow(corner.position);
    }
    if (centred) {
        // A fan about the middle (the last corner) over every piece of the outline.
        const u32 outline = count - 1;
        const u32 middle = first + outline;
        for (u32 i = 0; i < outline; ++i) {
            batch.indices.insert(batch.indices.end(), {middle, first + i, first + ((i + 1) % outline)});
        }
        for (u32 i = 0; i < outline; ++i) {
            batch.lines.insert(batch.lines.end(), {first + i, first + ((i + 1) % outline)});
        }
    } else {
        for (u32 i = 1; i + 1 < count; ++i) {
            batch.indices.insert(batch.indices.end(), {first, first + i, first + i + 1});
        }
        for (u32 i = 0; i < count; ++i) {
            batch.lines.insert(batch.lines.end(), {first + i, first + ((i + 1) % count)});
        }
    }
    SectorRange& range = batch.sectors.back();
    range.indexCount = static_cast<u32>(batch.indices.size()) - range.firstIndex;
    range.lineCount = static_cast<u32>(batch.lines.size()) - range.firstLine;
}

void MeshBuilder::addFacePolygon(std::size_t face, std::size_t faceCount, const std::string& texture,
                                 std::span<const Corner> corners, float darkness, u16 sector, bool centred,
                                 Vec4 facing) {
    if (corners.size() < 3) {
        return;
    }
    const PolygonStyle style{};
    const BatchKey key{style.layer, texture, style.colorKey, style.water, style.terrain};
    const auto first = static_cast<u32>(m_batches[key].vertices.size());
    addPolygon(texture, corners, darkness, sector, style, centred, facing);
    m_placed.push_back({.face = face, .key = key, .first = first, .count = static_cast<u32>(corners.size())});
    m_faceCount = faceCount;
}

void MeshBuilder::addPortal(std::span<const Vec3> corners) {
    for (std::size_t i = 0; i < corners.size(); ++i) {
        m_mesh.portalLines.push_back(corners[i]);
        m_mesh.portalLines.push_back(corners[(i + 1) % corners.size()]);
    }
}

void MeshBuilder::addInvisible(std::span<const Vec3> corners) {
    for (std::size_t i = 1; i + 1 < corners.size(); ++i) {
        m_mesh.invisibleTriangles.insert(m_mesh.invisibleTriangles.end(),
                                         {corners[0], corners[i], corners[i + 1]});
    }
}

WorldMesh MeshBuilder::finish(const data::TextureFrameTable* animations) {
    if (!m_any) {
        m_mesh.boundsMin = Vec3(0.0f);
        m_mesh.boundsMax = Vec3(0.0f);
    }
    m_mesh.batches.reserve(m_batches.size());
    std::map<BatchKey, u32> batchIndex;
    for (auto& [key, batch] : m_batches) {
        if (animations != nullptr) {
            batch.animation = animationFrames(*animations, batch.texture, m_lookup);
        }
        batchIndex[key] = static_cast<u32>(m_mesh.batches.size());
        m_mesh.batches.push_back(std::move(batch));
    }
    m_batches.clear();
    if (m_faceCount > 0) {
        m_mesh.faces.assign(m_faceCount, FaceVertices{});
        for (const PlacedFace& placed : m_placed) {
            m_mesh.faces[placed.face] = {
                .batch = batchIndex[placed.key], .first = placed.first, .count = placed.count};
        }
    }
    return std::move(m_mesh);
}

} // namespace mm6r::assets
