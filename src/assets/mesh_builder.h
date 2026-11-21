#pragma once

// Internal: collects textured convex polygons into the batches of a WorldMesh.

#include "mm6r/assets/indoor_mesh.h"

#include <map>
#include <optional>
#include <span>
#include <string>

namespace mm6r::assets {

class MeshBuilder {
public:
    // A polygon corner: position and texture coordinates in texture sizes.
    struct Corner {
        Vec3 position{0.0f};
        float u = 0.0f;
        float v = 0.0f;
    };

    explicit MeshBuilder(const TextureSizeLookup& textureSize);

    // Size of a texture, looked up once; nullopt if it does not exist.
    [[nodiscard]] std::optional<IVec2> textureSize(const std::string& texture);

    // Adds a convex polygon as a triangle fan, outlined. Polygons must come in
    // ascending sector order, so that every batch groups them by sector.
    void addPolygon(const std::string& texture, std::span<const Corner> corners, float darkness, u16 sector);

    // Adds the outline of a portal.
    void addPortal(std::span<const Vec3> corners);

    // The mesh, batches sorted by texture name; batches whose texture starts
    // an animation of `animations` (may be null) get its frames.
    [[nodiscard]] WorldMesh finish(const data::TextureFrameTable* animations);

private:
    void grow(Vec3 point);

    const TextureSizeLookup& m_lookup;
    std::map<std::string, std::optional<IVec2>> m_sizes;
    std::map<std::string, MeshBatch> m_batches;
    WorldMesh m_mesh;
    bool m_any = false;
};

} // namespace mm6r::assets
