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

// Indoor map state (*.dlv in games.lod, unpacked), read together with the
// map's BLV, which gives the door count and the door data size. Layout,
// verified on the initial states of all 52 MM6 maps (03-data-formats.md):
//
//   header, 883 bytes (zero in every initial state)
//   u32 count, monsters, 548 bytes each (char[32] name first)
//   u32 count, objects, 100 bytes each
//   u32 count, chests, 4204 bytes each: u16 type, u16 flags, 140 items of
//     28 bytes, 140 x i16 inventory grid
//   BLV door count x doors, 80 bytes each:
//     +0 u32 attributes, +4 u32 id, +8 u32 time since triggered,
//     +12 3 x i32 direction (16.16), +24 i32 move length, +28 i32 open
//     speed, +32 i32 close speed, +36 8 x u32 run-time pointers,
//     +68 u16 vertex count, face count, sector count, offset count,
//     +76 u16 state, +78 padding
//   door data (BLV door data size): per door i16 arrays of vertex ids, face
//     ids, sector ids, texture delta u (per face), texture delta v (per
//     face), x, y, z offsets (the BLV positions of the door vertices)
//   200 bytes event variables, 56 bytes time
// Records not decoded yet are kept as stored.

struct DlvMonster {
    std::string name;
    std::array<std::byte, 548> raw{};
};

struct DlvObject {
    std::array<std::byte, 100> raw{};
};

struct DlvChest {
    std::uint16_t type = 0;
    std::uint16_t flags = 0;
    std::array<std::byte, 140 * 28> items{};
    std::array<std::int16_t, 140> inventory{};
};

struct DlvDoor {
    std::uint32_t attributes = 0;
    std::uint32_t id = 0;
    std::uint32_t timeSinceTriggered = 0;
    std::array<std::int32_t, 3> direction{}; // 16.16
    std::int32_t moveLength = 0;
    std::int32_t openSpeed = 0;
    std::int32_t closeSpeed = 0;
    std::uint16_t state = 0; // 0 and 2 observed (open-questions.md)
    std::vector<std::uint16_t> vertices;
    std::vector<std::uint16_t> faces;
    std::vector<std::uint16_t> sectors;
    std::vector<std::int16_t> textureDeltaU; // per face
    std::vector<std::int16_t> textureDeltaV; // per face
    std::vector<std::int16_t> xOffsets;
    std::vector<std::int16_t> yOffsets;
    std::vector<std::int16_t> zOffsets;
};

struct DlvMap {
    std::array<std::byte, 883> header{};
    std::vector<DlvMonster> monsters;
    std::vector<DlvObject> objects;
    std::vector<DlvChest> chests;
    std::vector<DlvDoor> doors;
    std::array<std::byte, 200> eventVariables{};
    std::array<std::byte, 56> time{};
};

// Parses an unpacked *.dlv of the map `geometry`. Fails on truncated data,
// trailing bytes, door data that disagrees with the BLV size, and door
// vertex, face or sector ids outside the BLV tables.
core::Result<DlvMap> parseDlv(std::span<const std::byte> bytes, const BlvMap& geometry,
                              const std::string& source);

} // namespace mm6r::data
