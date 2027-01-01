#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/blv.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// Outdoor map (*.odm in games.lod, unpacked). Layout, verified on all 15 MM6
// maps (03-data-formats.md):
//
//   header, 176 bytes: char[32] name, char[32] file name, char[32] version
//     ("MM6 Outdoor v1.11"), char[32] sky texture, char[32] tile set,
//     4 x (u16 tile group, u16 first tile)
//   128 x 128 u8 heights (x 32 = map z), 128 x 128 u8 tiles, 128 x 128 u8
//     attributes; row 0 is the north edge, column 0 the west edge, a cell is
//     512 map units, the map centre is at x = y = 0
//   u32 count, model headers, 188 bytes each: char[32] name, char[32] second
//     name, then 31 x i32: +0x40, vertex count (+0x44), run-time pointer,
//     face count (+0x4C), +0x50, 2 run-time pointers, BSP node count (+0x5C),
//     run-time pointer, +0x64, +0x68, +0x6C, position 3 x i32 (+0x70),
//     6 x i32 (+0x7C), 6 x i32 (+0x94), centre 3 x i32 (+0xAC), radius (+0xB8)
//   per model: vertices (3 x i32), faces (308 bytes each), u16 per face
//     (run time), BSP nodes (8 bytes each), char[10] texture per face
//   u32 count, decorations (as in *.blv)
//   u32 count, u16 face ids; then 128 x 128 u32: per cell, the index of its
//     first entry in the face ids
//   u32 count, spawn points (as in *.blv)
//
// Face, 308 bytes:
//   +0 i32 plane normal x, y, z (16.16), i32 plane distance; +16 3 x i32
//   floor height coefficients; +28 u32 attributes; +32 20 x u16 vertex ids,
//   then 20 x i16 each: texture u, texture v, x, y, z displacements (up to
//   20 vertices; with fewer, the entry after the last vertex repeats the
//   first); +272 u16 bitmap (run
//   time), i16 texture delta u, i16 texture delta v; +278 bounding box
//   6 x i16; +290 i16 cog number, i16 event id, i16 cog trigger, i16 (+0x128);
//   +298 4 bytes; +302 u8 vertex count, u8 polygon type, u8 (+0x130), u8
//   (+0x131); +306 2 bytes padding.
// Fields named unknownXX are kept as stored, at offset XX of their record.

inline constexpr std::size_t kOdmCells = 128;
inline constexpr std::int32_t kOdmCellSize = 512;
inline constexpr std::int32_t kOdmHeightScale = 32;

struct OdmFace {
    // Not drawn: event triggers stepped on and invisible walls (05-rendering.md).
    static constexpr std::uint32_t kInvisible = 0x00002000;
    static constexpr std::uint32_t kUntouchable = 0x20000000; // as BlvFace's
    // Clicking the face runs its event; stepping on it does (03-data-formats.md).
    static constexpr std::uint32_t kClickable = 0x02000000;
    static constexpr std::uint32_t kSteppedOn = 0x04000000;

    std::array<std::int32_t, 3> normal{}; // 16.16
    std::int32_t distance = 0;            // 16.16
    std::array<std::int32_t, 3> floorHeight{};
    std::uint32_t attributes = 0;
    std::vector<std::uint16_t> vertices; // without the closing repeat
    std::vector<std::int16_t> textureU;
    std::vector<std::int16_t> textureV;
    std::vector<std::int16_t> xDisplacements;
    std::vector<std::int16_t> yDisplacements;
    std::vector<std::int16_t> zDisplacements;
    std::int16_t textureDeltaU = 0;
    std::int16_t textureDeltaV = 0;
    BlvBox bounds;
    std::int16_t cogNumber = 0;
    std::int16_t event = 0;
    std::int16_t cogTrigger = 0;
    std::int16_t unknown128 = 0;
    std::array<std::uint8_t, 4> unknown12A{};
    std::uint8_t polygonType = 0; // BlvPolygonType values
    std::uint8_t unknown130 = 0;
    std::uint8_t unknown131 = 0;
    std::string texture; // bitmaps.lod

    [[nodiscard]] bool invisible() const noexcept { return (attributes & kInvisible) != 0; }
    [[nodiscard]] bool untouchable() const noexcept { return (attributes & kUntouchable) != 0; }
};

struct OdmModel {
    std::string name;
    std::string name2;
    std::int32_t unknown40 = 0;
    std::int32_t unknown50 = 0;
    std::array<std::int32_t, 3> unknown64{};
    std::array<std::int32_t, 3> position{};
    std::array<std::int32_t, 6> unknown7C{};
    std::array<std::int32_t, 6> unknown94{};
    // The centre of the model and its radius round it (read from the exe,
    // 0x454d84, where an encounter may come: rules::RestRules::Encounter).
    std::array<std::int32_t, 3> center{};
    std::int32_t radius = 0;
    std::vector<std::array<std::int32_t, 3>> vertices;
    std::vector<OdmFace> faces;
    std::vector<BlvBspNode> bspNodes;
};

struct OdmMap {
    std::string name;
    std::string fileName;
    std::string version;
    std::string sky;     // bitmaps.lod
    std::string tileSet; // bitmaps.lod
    std::array<std::array<std::uint16_t, 2>, 4> tileGroups{};
    std::vector<std::uint8_t> heights;    // kOdmCells^2, row by row from the north
    std::vector<std::uint8_t> tiles;      // same order
    std::vector<std::uint8_t> attributes; // same order
    std::vector<OdmModel> models;
    std::vector<BlvDecoration> decorations;
    std::vector<std::uint16_t> faceIds;
    std::vector<std::uint32_t> faceIdCells; // kOdmCells^2 indices into faceIds
    std::vector<BlvSpawn> spawns;
};

core::Result<OdmMap> parseOdm(std::span<const std::byte> bytes, const std::string& source);

// Index in dtile.bin of a terrain tile value of `map`: values below 90 are
// indices themselves; from 90 on, every 36 values form a group whose first
// tile is given by `map.tileGroups` (the fourth group runs on to 255).
// Checked on every cell of the 15 MM6 maps (03-data-formats.md).
[[nodiscard]] std::size_t terrainTileIndex(const OdmMap& map, std::uint8_t value);

} // namespace mm6r::data
