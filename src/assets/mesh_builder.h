#pragma once

// Internal: collects textured convex polygons into the batches of a WorldMesh.

#include "mm6r/assets/indoor_mesh.h"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

namespace mm6r::assets {

// How a polygon's batch is drawn (MeshBatch).
struct PolygonStyle {
    u8 layer = MeshBatch::kMainLayer;
    bool colorKey = false;
    bool water = false;
    bool terrain = false;
    // A terrain cell kept to its own tile: one beside a cell of another
    // tile, whose other edge would show at their border (05-rendering.md).
    bool held = false;
};

class MeshBuilder {
public:
    // A polygon corner: position and texture coordinates in texture sizes.
    struct Corner {
        Vec3 position{0.0f};
        float u = 0.0f;
        float v = 0.0f;
        // The normal at the corner, for a smooth surface (the terrain); 0:
        // the polygon's `facing`.
        Vec3 normal{0.0f};
    };

    explicit MeshBuilder(const TextureSizeLookup& textureSize);

    // Size of a texture, looked up once; nullopt if it does not exist.
    [[nodiscard]] std::optional<IVec2> textureSize(const std::string& texture);

    // Adds a convex polygon as a triangle fan, outlined. Polygons must come in
    // ascending sector order, so that every batch groups them by sector.
    // `facing`: the plane's normal and the sector counted from 1 its corners
    // carry for the lights (WorldVertex); 0, every light.
    void addPolygon(const std::string& texture, std::span<const Corner> corners, float darkness, u16 sector,
                    PolygonStyle style = {}, bool centred = false, Vec4 facing = Vec4(0.0f));

    // The same, remembering where the corners of face `face` of the map go
    // (WorldMesh::faces, for `faceCount` faces); `centred`: the last corner is
    // the polygon's middle and the fan is about it, the rest its outline.
    void addFacePolygon(std::size_t face, std::size_t faceCount, const std::string& texture,
                        std::span<const Corner> corners, float darkness, u16 sector, bool centred = false,
                        Vec4 facing = Vec4(0.0f));

    // Adds the outline of a portal.
    void addPortal(std::span<const Vec3> corners);

    // Adds an invisible face (a triangle fan), kept apart for debugging.
    void addInvisible(std::span<const Vec3> corners);

    // The mesh, batches sorted by layer and texture name; batches whose texture starts
    // an animation of `animations` (may be null) get its frames.
    [[nodiscard]] WorldMesh finish(const data::TextureFrameTable* animations);

private:
    void grow(Vec3 point);

    const TextureSizeLookup& m_lookup;
    std::map<std::string, std::optional<IVec2>> m_sizes;
    using BatchKey = std::tuple<u8, std::string, bool, bool, bool>;
    std::map<BatchKey, MeshBatch> m_batches;
    struct PlacedFace {
        std::size_t face = 0;
        BatchKey key;
        u32 first = 0;
        u32 count = 0;
    };
    std::vector<PlacedFace> m_placed;
    std::size_t m_faceCount = 0;
    WorldMesh m_mesh;
    bool m_any = false;
};

} // namespace mm6r::assets
