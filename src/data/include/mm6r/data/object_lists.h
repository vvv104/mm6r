#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// One decoration kind of ddeclist.bin (icons.lod).
//
// Record, 80 bytes:
//   +0   char[32] name (maps place decorations by this name)
//   +32  char[32] description
//   +64  i16 (0 in every record)
//   +66  u16 height, +68 u16 radius, +70 i16 light radius
//   +72  u16 sprite: index in dsft.bin of the first frame of its group
//   +74  u16 flags, +76 i16 sound id, +78 u16
//
// Source: observed on the 230 records of the MM6 table (03-data-formats.md).
struct DecorationDesc {
    static constexpr std::uint16_t kMarker = 0x0020; // a place, not drawn (the party start)

    std::string name;
    std::string description;
    std::int16_t unknown40 = 0;
    std::uint16_t height = 0;
    std::uint16_t radius = 0;
    std::int16_t lightRadius = 0;
    std::uint16_t spriteFrame = 0;
    std::uint16_t flags = 0;
    std::int16_t sound = 0;
    std::uint16_t unknown4E = 0;

    [[nodiscard]] bool marker() const noexcept { return (flags & kMarker) != 0; }
};

// One monster kind of dmonlist.bin (icons.lod).
//
// Record, 148 bytes:
//   +0   u16 height, +2 u16 radius, +4 u16 speed, +6 i16 (0 in every record)
//   +8   4 x u16 sound ids
//   +16  char[32] name (internal, not shown to the player)
//   +48  10 x char[10] sprite groups of dsft.bin, by MonsterPose; the last
//        two are empty in every record
//
// Source: observed on the 173 records of the MM6 table (03-data-formats.md).
enum class MonsterPose : std::uint8_t {
    Standing,
    Walking,
    MeleeAttack,
    RangedAttack,
    Hit,
    Dying,
    Dead,
    Fidget,
};

struct MonsterDesc {
    std::uint16_t height = 0;
    std::uint16_t radius = 0;
    std::uint16_t speed = 0;
    std::int16_t unknown06 = 0;
    std::array<std::uint16_t, 4> sounds{};
    std::string name;
    std::array<std::string, 10> sprites; // group names, indexed by MonsterPose

    [[nodiscard]] const std::string& sprite(MonsterPose pose) const noexcept {
        return sprites[static_cast<std::size_t>(pose)];
    }
};

// One object kind of dobjlist.bin (icons.lod): items lying on the ground and
// what flies (projectiles, spells).
//
// Record, 52 bytes:
//   +0   char[32] name
//   +32  u16 id (the kind maps and the "Sprite Index" of ITEMS.TXT name)
//   +34  u16 radius, +36 u16 height, +38 u16 flags
//   +40  u16 sprite: index in dsft.bin of the first frame of its group
//   +42  10 bytes not decoded
//
// Source: observed on the 232 records of the MM6 table (03-data-formats.md).
struct ObjectDesc {
    std::string name;
    std::uint16_t id = 0;
    std::uint16_t radius = 0;
    std::uint16_t height = 0;
    std::uint16_t flags = 0;
    std::uint16_t spriteFrame = 0;
    std::uint16_t lifetime = 0; // ticks (128 a second) one that does not last lasts
    std::uint16_t speed = 0;    // units a second one launched flies at
};

// ddeclist.bin: u32 count, records.
class DecorationList {
public:
    static core::Result<DecorationList> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const DecorationDesc> entries() const noexcept { return m_entries; }
    // The first decoration named `name` (ignoring case).
    [[nodiscard]] const DecorationDesc* find(std::string_view name) const;

private:
    std::vector<DecorationDesc> m_entries;
};

// dmonlist.bin: u32 count, records. Maps refer to a monster kind by its
// 1-based position in the table.
class MonsterList {
public:
    static core::Result<MonsterList> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const MonsterDesc> entries() const noexcept { return m_entries; }
    // The monster kind with 1-based id `id`; null if out of range.
    [[nodiscard]] const MonsterDesc* byId(std::size_t id) const;

private:
    std::vector<MonsterDesc> m_entries;
};

// dobjlist.bin: u32 count, records.
class ObjectList {
public:
    static core::Result<ObjectList> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const ObjectDesc> entries() const noexcept { return m_entries; }
    // The object kind with id `id`; null if none.
    [[nodiscard]] const ObjectDesc* byId(std::uint16_t id) const;

private:
    std::vector<ObjectDesc> m_entries;
};

// A kind of chest (dchest.bin of icons.lod, 36 bytes each after a u32
// count): its name (32 bytes), the columns and rows of its grid (u8 each)
// and the number of its picture (u16: CHEST0<n> of icons.lod). Every kind of
// MM6 has 14 x 10 cells, as the 140 items a chest of a map keeps.
struct ChestDesc {
    std::string name;
    std::uint8_t columns = 0;
    std::uint8_t rows = 0;
    std::uint16_t picture = 0;
};

class ChestList {
public:
    static core::Result<ChestList> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const ChestDesc> entries() const noexcept { return m_entries; }

private:
    std::vector<ChestDesc> m_entries;
};

} // namespace mm6r::data
