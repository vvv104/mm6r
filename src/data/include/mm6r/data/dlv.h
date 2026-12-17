#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/party_save.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// Indoor map state (*.dlv in games.lod, unpacked), read together with the
// map's BLV, which gives the door count and the door data size. Layout,
// verified on the initial states of all 52 MM6 maps (03-data-formats.md):
//
//   header, 883 bytes (zero in every initial state; in a save 8 bytes,
//     then which outlines of the BLV the party has seen: dlvSeenOutlines)
//   u32 count, monsters, 548 bytes each: +0 char[32] name, +0x28 i16 hit
//     points (read from the exe), +0x34 u8 monster
//     kind (1-based id in dmonlist.bin), +0x78 u16 radius, height, speed,
//     +0x7E 3 x i16 position, +0x84 3 x i16 velocity, +0x8A u16 yaw,
//     +0x8E i16 sector, +0x92 3 x i16 start position
//   u32 count, objects, 100 bytes each: +0 u16 kind (its id in
//     dobjlist.bin, the "Sprite Index" of its item in ITEMS.TXT; 0 in a
//     few), +2 u16 its record in dobjlist.bin (one off in a few: the kind is
//     what agrees with the item), +4 3 x i32 position, +28 i16 sector (0
//     outdoors), +36 the item: i32 its number in ITEMS.TXT, then 24 bytes
//   u32 count, chests, 4204 bytes each: u16 type, u16 flags, 140 items of
//     28 bytes (i32 the number in ITEMS.TXT, or -1..-6 a random item of
//     that treasure level; 0 an empty slot), 140 x i16 inventory grid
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
    std::int16_t hitPoints = 0;
    std::uint8_t kind = 0; // 1-based id in dmonlist.bin
    // 0 peaceful, 1 to 3 hostile when the party comes near, 4 hostile
    // (MONSTERS.TXT Hst; read from the exe).
    std::uint8_t hostility = 0;
    // Struck as it fled, it never flees for its wounds again (the flag
    // 0x20000 of +0x24; read from the exe).
    bool cornered = false;
    // It has seen the party or been seen by it: woken, and marked on the
    // map with Wizard Eye; never cleared (the flag 0x8000 of +0x24; read
    // from the exe: set at 0x401ddd, tested for the map at 0x437bb3).
    bool seen = false;
    std::uint16_t radius = 0;
    std::uint16_t height = 0;
    std::array<std::int16_t, 3> position{};
    std::uint16_t yaw = 0; // 0 in every initial state
    // What it is doing (the exe's states: 5 dead, 11 gone); 0 in every initial state.
    std::uint16_t aiState = 0;
    std::int16_t sector = 0;
    std::array<std::int16_t, 3> startPosition{};
    // The item it carries (+0xA4, 0 none; the Spider Queen her heart), given
    // when it is searched dead and then cleared (read from the exe).
    std::int16_t carried = 0;
    // The spells on it (+0xC4, nine of 16 bytes: i64 when it ends in game
    // ticks, 0 none; i16 power; i16 mastery; read from the exe).
    struct Spell {
        std::int64_t expires = 0;
        std::int16_t power = 0;
        std::int16_t mastery = 0;
    };
    std::array<Spell, 9> spells{};
    // Raised by Reanimate: no treasure on it (the exe clears its treasure).
    bool bare = false;
    std::array<std::byte, 548> raw{}; // the whole record as stored
};

// Something lying on the map: an item on the ground in every initial state.
struct DlvObject {
    std::uint16_t kind = 0;       // its id in dobjlist.bin
    std::uint16_t descriptor = 0; // its record in dobjlist.bin
    std::array<std::int32_t, 3> position{};
    std::int16_t sector = 0;          // 0 outdoors
    std::int32_t item = 0;            // its number in ITEMS.TXT
    std::array<std::byte, 100> raw{}; // the whole record as stored
};

struct DlvChest {
    static constexpr std::size_t kSlots = 140;
    static constexpr std::size_t kItemSize = 28;
    // Its items are laid out, at its first opening (read from the exe): a
    // cell of `inventory` holds the slot + 1 of the item that starts there,
    // and -(1 + that cell) where the item covers others.
    static constexpr std::uint16_t kLaidOut = 2;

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
    // 0 closed, 1 opening, 2 open, 3 closing (read from the exe); 0 and 2
    // in every initial state.
    std::uint16_t state = 0;
    std::vector<std::uint16_t> vertices;
    std::vector<std::uint16_t> faces;
    std::vector<std::uint16_t> sectors;
    std::vector<std::int16_t> textureDeltaU; // per face
    std::vector<std::int16_t> textureDeltaV; // per face
    std::vector<std::int16_t> xOffsets;
    std::vector<std::int16_t> yOffsets;
    std::vector<std::int16_t> zOffsets;
    std::array<std::byte, 80> raw{}; // the record as stored
};

// The items of `chest` slot by slot, all of them (140), an empty one 0:
// numbers in ITEMS.TXT, or -1..-7 for a random item of that treasure level.
[[nodiscard]] std::vector<std::int32_t> chestItems(const DlvChest& chest);
// The item in `slot` of `chest` with all a save keeps of it, and that of an
// object on the ground.
[[nodiscard]] SavedItem chestItem(const DlvChest& chest, std::size_t slot);
void setChestItem(DlvChest& chest, std::size_t slot, const SavedItem& item);
[[nodiscard]] SavedItem objectItem(const DlvObject& object);
void setObjectItem(DlvObject& object, const SavedItem& item);

struct DlvMap {
    std::array<std::byte, 883> header{};
    std::vector<DlvMonster> monsters;
    std::vector<DlvObject> objects;
    std::vector<DlvChest> chests;
    std::vector<DlvDoor> doors;
    std::array<std::byte, 200> eventVariables{};
    std::array<std::byte, 56> time{};
};

// Which outlines of the map's BLV (BlvMap::outlines, by index) the party
// has seen, as a save keeps it in the header of the map's *.dlv (read from
// the exe): bits from byte 8 on, the high bit first, kDlvOutlineBits of them.
inline constexpr std::size_t kDlvOutlineBits = 875 * 8;
[[nodiscard]] std::vector<bool> dlvSeenOutlines(const std::array<std::byte, 883>& header);
void putDlvSeenOutlines(std::array<std::byte, 883>& header, const std::vector<bool>& seen);

// The day (the first 1) a map was last made anew, as a save keeps it in the
// header of the map's *.dlv or *.ddm: a u32 at byte 4, after how many times
// it was (verified on saves of the original); 0 for one not visited.
[[nodiscard]] std::uint32_t mapMadeOn(std::span<const std::byte> header);
[[nodiscard]] std::uint32_t timesMapMade(std::span<const std::byte> header);
void putMapMade(std::span<std::byte> header, std::uint32_t times, std::uint32_t day);

// When the party last left a map (game ticks), the first of the 56 bytes at
// the end of its state (read from the exe); the rest is its sky and weather.
[[nodiscard]] std::uint64_t mapLeftAt(std::span<const std::byte> time);
void putMapLeftAt(std::span<std::byte> time, std::uint64_t ticks);
// The sky of an outdoor map, a texture of bitmaps.lod, 12 bytes after that
// time (read from the exe); empty for a map not visited.
[[nodiscard]] std::string mapSky(std::span<const std::byte> time);
void putMapSky(std::span<std::byte> time, std::string_view sky);
// The fog of an outdoor map, after its sky (found in the exe: 0x689c8c,
// written at 0x47c3a6): u32 flags, bit 0 the fog on, then i32 where it
// begins and i32 where it is whole.
struct MapFog {
    std::uint32_t flags = 0;
    std::int32_t start = 0;
    std::int32_t end = 0;
    [[nodiscard]] bool on() const noexcept { return (flags & 1U) != 0; }
};
[[nodiscard]] MapFog mapFog(std::span<const std::byte> time);
void putMapFog(std::span<std::byte> time, const MapFog& fog);

// The vertices of `geometry` as the map starts: the doors that start open
// (state 2 in `state`) moved by direction x move length from their offsets
// (open-questions.md); the stored positions where `state` is null.
[[nodiscard]] std::vector<Vec3> startingVertexPositions(const BlvMap& geometry, const DlvMap* state);

// Parses an unpacked *.dlv of the map `geometry`. Fails on truncated data,
// trailing bytes, door data that disagrees with the BLV size, and door
// vertex, face or sector ids outside the BLV tables.
core::Result<DlvMap> parseDlv(std::span<const std::byte> bytes, const BlvMap& geometry,
                              const std::string& source);

// `map` as parseDlv reads it: what is understood of a record is written over
// its `raw`.
[[nodiscard]] std::vector<std::byte> writeDlv(const DlvMap& map);

} // namespace mm6r::data
