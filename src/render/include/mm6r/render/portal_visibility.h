#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/render/camera.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::render {

// Sector of an indoor map that holds `point`: among the sectors whose box
// holds it, the one whose floor (or fluid) polygon right under the point is
// highest; a floor up to kFloorTolerance above the point still counts.
// nullopt if the point is in no sector (05-rendering.md). `vertices`, when
// given, are the map's vertices where moving faces (doors) have them; else
// the stored ones.
inline constexpr float kFloorTolerance = 64.0f;
[[nodiscard]] std::optional<std::size_t> findSector(const data::BlvMap& map, Vec3 point,
                                                    std::span<const Vec3> vertices = {});

// Sectors seen from `camera`, which is in sector `start`, through the
// portals: flags indexed by sector. A sector is seen when a chain of portals
// leads to it and every portal of the chain is on screen within the screen
// rectangle of the portals before it. `aspect` is the viewport width / height.
// `vertices` as for findSector: a portal grows as the door it belongs to
// opens.
[[nodiscard]] std::vector<bool> visibleSectors(const data::BlvMap& map, const Camera& camera, float aspect,
                                               std::size_t start, std::span<const Vec3> vertices = {});

// Faces of the map on screen from `camera` (in sector `start`): flags
// indexed by face. A face is on screen when it is no portal, faces the
// camera, and of a sector seen (visibleSectors) some of it is within the
// screen rectangle that sector is seen through: what the exe draws and marks
// seen for the map (FUN_00437220 reads the mark). `aspect` and `vertices` as
// for visibleSectors.
[[nodiscard]] std::vector<bool> facesOnScreen(const data::BlvMap& map, const Camera& camera, float aspect,
                                              std::size_t start, std::span<const Vec3> vertices = {});

// A run of consecutive indices to draw.
struct IndexRun {
    u32 first = 0;
    u32 count = 0;

    bool operator==(const IndexRun&) const = default;
};

// The triangle (or, with `lines`, outline) indices of a batch's sector
// ranges whose sector is flagged in `sectors`, adjacent ranges joined. An
// empty `sectors` flags every sector; ranges of sectors past its end are
// left out.
[[nodiscard]] std::vector<IndexRun> visibleRuns(std::span<const assets::SectorRange> ranges,
                                                const std::vector<bool>& sectors, bool lines);

} // namespace mm6r::render
