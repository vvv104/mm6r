#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// Indoor map geometry (*.blv in games.lod, unpacked). Layout, verified on all
// 52 MM6 maps (03-data-formats.md):
//
//   header, 136 bytes: char[104] (unused), u32 face data size, u32 sector
//     data size, u32 sector light data size, u32 door data size, 16 zero bytes
//   u32 count, vertices: 3 x i16
//   u32 count, faces, 80 bytes each:
//     +0  i32 plane normal x, y, z (16.16), i32 plane distance
//     +16 i32 floor height coefficients a, b, c
//     +28 u32 attributes
//     +32 6 x u32 run-time pointers
//     +56 u16 face extra, +58 u16 bitmap (run time), +60 u16 sector,
//     +62 i16 back sector, +64 bounding box 6 x i16 (min x, max x, min y,
//     max y, min z, max z), +76 u8 polygon type, +77 u8 vertex count
//   face data: per face 6 arrays of (vertex count + 1) i16: vertex ids,
//     x, y, z displacements, texture u, texture v (last entry repeats the
//     first)
//   char[10] texture name per face
//   u32 count, face extras, 36 bytes each (+12 face id, +20 texture delta u,
//     +22 texture delta v, +26 event id); then char[10] per extra
//   u32 count, sectors, 116 bytes each: u32 flags; 11 x (u16 count, u16
//     padding, u32 pointer) for floors, walls, ceilings, fluids, portals,
//     faces (padding: non-BSP face count), cylinder faces, cogs, decorations,
//     markers, lights; 3 x i16; i16 darkness (+0x62); 2 x i16; bounding box
//     6 x i16
//   sector data: u16 ids of floors..markers (no cylinder faces) of every
//     sector; then sector light data: u16 light ids of every sector
//   u32 door count (doors are in *.dlv)
//   u32 count, decorations, 28 bytes each (+0 u16 description id, +2 u16
//     flags, +4 3 x i32 position, +16 i32 rotation, +20 4 x u16); then
//     char[32] name per decoration
//   u32 count, lights, 12 bytes each: 3 x i16 position, i16 (0), i16
//     brightness, i16 radius
//   u32 count, BSP nodes: i16 front, back, coplanar offset, coplanar count
//   u32 count, spawns, 20 bytes each: 3 x i32 position, u16 radius, kind,
//     index, attributes
//   u32 count, outlines, 12 bytes each: u16 vertex 1, 2, face 1, 2, i16 z,
//     u16 flags
// Fields named unknownXX are kept as stored, at offset XX of their record.

struct BlvVertex {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t z = 0;
};

struct BlvBox {
    std::int16_t minX = 0;
    std::int16_t maxX = 0;
    std::int16_t minY = 0;
    std::int16_t maxY = 0;
    std::int16_t minZ = 0;
    std::int16_t maxZ = 0;
};

enum class BlvPolygonType : std::uint8_t {
    Wall = 1,
    Floor = 3,
    SlopedFloor = 4,
    Ceiling = 5,
    SlopedCeiling = 6,
};

struct BlvFace {
    static constexpr std::uint32_t kPortal = 0x00000001;
    // Not drawn: event triggers stepped on and invisible walls (05-rendering.md).
    static constexpr std::uint32_t kInvisible = 0x00002000;
    // Walked through (read from the exe: the searches for floors, ceilings and walls skip it).
    static constexpr std::uint32_t kUntouchable = 0x20000000;
    // The texture moves with the door that moves some of the face's vertices
    // (the leaf of a door, not its frame); observed on the doors of every
    // indoor map, the sliding leaves of Goblinwatch's coded gate among them
    // (08-gameplay-systems.md).
    static constexpr std::uint32_t kTextureMovesWithDoor = 0x00040000;
    // Clicking the face runs its event; stepping on it does (03-data-formats.md).
    static constexpr std::uint32_t kClickable = 0x02000000;
    static constexpr std::uint32_t kSteppedOn = 0x04000000;
    // Water underfoot: the footsteps on it sound of water (read from the exe).
    static constexpr std::uint32_t kFluid = 0x00000010;

    std::array<std::int32_t, 3> normal{}; // 16.16
    std::int32_t distance = 0;            // 16.16
    std::array<std::int32_t, 3> floorHeight{};
    std::uint32_t attributes = 0;
    std::uint16_t extra = 0;
    std::uint16_t sector = 0;
    std::int16_t backSector = 0;
    BlvBox bounds;
    std::uint8_t polygonType = 0;
    // Per vertex, without the closing repeat of the first vertex. Empty for
    // the faces stored with 0 vertices.
    std::vector<std::uint16_t> vertices;
    std::vector<std::int16_t> xDisplacements;
    std::vector<std::int16_t> yDisplacements;
    std::vector<std::int16_t> zDisplacements;
    std::vector<std::int16_t> textureU;
    std::vector<std::int16_t> textureV;
    std::string texture; // bitmaps.lod

    [[nodiscard]] bool portal() const noexcept { return (attributes & kPortal) != 0; }
    [[nodiscard]] bool invisible() const noexcept { return (attributes & kInvisible) != 0; }
    [[nodiscard]] bool untouchable() const noexcept { return (attributes & kUntouchable) != 0; }
};

struct BlvFaceExtra {
    std::int16_t face = 0;
    std::int16_t textureDeltaU = 0;
    std::int16_t textureDeltaV = 0;
    std::uint16_t event = 0;
    std::array<std::byte, 36> raw{}; // the whole record as stored
    std::string name;                // mostly empty
};

struct BlvSector {
    std::uint32_t flags = 0;
    std::vector<std::uint16_t> floors;
    std::vector<std::uint16_t> walls;
    std::vector<std::uint16_t> ceilings;
    std::vector<std::uint16_t> fluids;
    std::vector<std::uint16_t> portals;
    std::vector<std::uint16_t> faces;
    std::uint16_t nonBspFaceCount = 0;
    std::uint16_t cylinderFaceCount = 0; // no ids stored
    std::vector<std::uint16_t> cogs;
    std::vector<std::uint16_t> decorations;
    std::vector<std::uint16_t> markers;
    std::vector<std::uint16_t> lights;
    std::array<std::int16_t, 3> unknown5C{};
    // Darkness the sector fades to with distance, 0 (none) to 31 (black)
    // (05-rendering.md).
    std::int16_t darkness = 0;
    std::array<std::int16_t, 2> unknown64{};
    BlvBox bounds;
};

struct BlvDecoration {
    std::uint16_t description = 0; // 0 in the file; `name` selects it
    std::uint16_t flags = 0;
    std::array<std::int32_t, 3> position{};
    std::int32_t rotation = 0;
    std::array<std::uint16_t, 4> unknown14{}; // +20; [1], at +22, is the event id
    std::string name;                         // ddeclist.bin

    // The event clicking the decoration runs; 0 for none (03-data-formats.md).
    [[nodiscard]] std::uint16_t event() const noexcept { return unknown14[1]; }
};

struct BlvLight {
    std::array<std::int16_t, 3> position{};
    static constexpr std::int16_t kOff = 8; // gives no light (read from the exe)
    std::int16_t flags = 0;                 // 0, or kOff in a few maps
    std::int16_t brightness = 0;            // 31; -31 once (open-questions.md)
    std::int16_t radius = 0;                // map units
};

struct BlvBspNode {
    std::int16_t front = 0;
    std::int16_t back = 0;
    std::int16_t coplanarOffset = 0;
    std::int16_t coplanarCount = 0;
};

struct BlvSpawn {
    std::array<std::int32_t, 3> position{};
    std::uint16_t radius = 0;
    std::uint16_t kind = 0;
    std::uint16_t index = 0;
    std::uint16_t attributes = 0;
};

struct BlvOutline {
    std::uint16_t vertex1 = 0;
    std::uint16_t vertex2 = 0;
    std::uint16_t face1 = 0;
    std::uint16_t face2 = 0;
    std::int16_t z = 0;
    std::uint16_t flags = 0;
};

struct BlvMap {
    std::uint32_t doorDataSize = 0; // of the door data in *.dlv
    std::vector<BlvVertex> vertices;
    std::vector<BlvFace> faces;
    std::vector<BlvFaceExtra> faceExtras;
    std::vector<BlvSector> sectors;
    std::uint32_t doorCount = 0;
    std::vector<BlvDecoration> decorations;
    std::vector<BlvLight> lights;
    std::vector<BlvBspNode> bspNodes;
    std::vector<BlvSpawn> spawns;
    std::vector<BlvOutline> outlines;
};

// Parses an unpacked *.blv. Fails on truncated data, trailing bytes, section
// sizes that disagree with the header, and ids that point outside their
// table (vertices of a face, faces of a sector, sector and extra of a face).
core::Result<BlvMap> parseBlv(std::span<const std::byte> bytes, const std::string& source);

} // namespace mm6r::data
