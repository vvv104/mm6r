#include "mm6r/data/object_lists.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <format>

#include "frame_timing.h"

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kDecorationSize = 80;
constexpr std::size_t kMonsterSize = 148;
constexpr std::size_t kObjectSize = 52;
constexpr std::size_t kObjectBeforeSpeed = 2;
constexpr std::size_t kObjectUndecoded = 4;

// Reads the u32 count and checks that `recordSize` records fill the rest.
Result<std::uint32_t> recordCount(BinaryReader& reader, std::span<const std::byte> bytes,
                                  std::size_t recordSize, const std::string& source) {
    const auto count = reader.read<std::uint32_t>();
    if (!count) {
        return makeError("truncated header", source);
    }
    const std::size_t expected = 4 + (std::size_t{count.value()} * recordSize);
    if (bytes.size() != expected) {
        return makeError(std::format("size {} does not match {} records", bytes.size(), count.value()),
                         source);
    }
    return count.value();
}

} // namespace

Result<DecorationList> DecorationList::parse(std::span<const std::byte> bytes) {
    const std::string source = "ddeclist.bin";
    BinaryReader reader(bytes, source);
    const auto count = recordCount(reader, bytes, kDecorationSize, source);
    if (!count) {
        return count.error();
    }
    DecorationList list;
    list.m_entries.reserve(count.value());
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        DecorationDesc desc;
        desc.name = reader.readFixedString(32).value();
        desc.description = reader.readFixedString(32).value();
        desc.unknown40 = reader.read<std::int16_t>().value();
        desc.height = reader.read<std::uint16_t>().value();
        desc.radius = reader.read<std::uint16_t>().value();
        desc.lightRadius = reader.read<std::int16_t>().value();
        desc.spriteFrame = reader.read<std::uint16_t>().value();
        desc.flags = reader.read<std::uint16_t>().value();
        desc.sound = reader.read<std::int16_t>().value();
        desc.unknown4E = reader.read<std::uint16_t>().value();
        list.m_entries.push_back(std::move(desc));
    }
    return list;
}

const DecorationDesc* DecorationList::find(std::string_view name) const {
    const auto it = std::ranges::find_if(
        m_entries, [name](const DecorationDesc& desc) { return detail::equalIgnoreCase(desc.name, name); });
    return it == m_entries.end() ? nullptr : &*it;
}

Result<ObjectList> ObjectList::parse(std::span<const std::byte> bytes) {
    const std::string source = "dobjlist.bin";
    BinaryReader reader(bytes, source);
    const auto count = recordCount(reader, bytes, kObjectSize, source);
    if (!count) {
        return count.error();
    }
    ObjectList list;
    list.m_entries.reserve(count.value());
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        ObjectDesc desc;
        desc.name = reader.readFixedString(32).value();
        desc.id = reader.read<std::uint16_t>().value();
        desc.radius = reader.read<std::uint16_t>().value();
        desc.height = reader.read<std::uint16_t>().value();
        desc.flags = reader.read<std::uint16_t>().value();
        desc.spriteFrame = reader.read<std::uint16_t>().value();
        desc.lifetime = reader.read<std::uint16_t>().value();
        (void)reader.skip(kObjectBeforeSpeed);
        desc.speed = reader.read<std::uint16_t>().value();
        (void)reader.skip(kObjectUndecoded);
        list.m_entries.push_back(std::move(desc));
    }
    return list;
}

const ObjectDesc* ObjectList::byId(std::uint16_t id) const {
    const auto it = std::ranges::find_if(m_entries, [id](const ObjectDesc& desc) { return desc.id == id; });
    return it == m_entries.end() ? nullptr : &*it;
}

Result<MonsterList> MonsterList::parse(std::span<const std::byte> bytes) {
    const std::string source = "dmonlist.bin";
    BinaryReader reader(bytes, source);
    const auto count = recordCount(reader, bytes, kMonsterSize, source);
    if (!count) {
        return count.error();
    }
    MonsterList list;
    list.m_entries.reserve(count.value());
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        MonsterDesc desc;
        desc.height = reader.read<std::uint16_t>().value();
        desc.radius = reader.read<std::uint16_t>().value();
        desc.speed = reader.read<std::uint16_t>().value();
        desc.unknown06 = reader.read<std::int16_t>().value();
        for (auto& sound : desc.sounds) {
            sound = reader.read<std::uint16_t>().value();
        }
        desc.name = reader.readFixedString(32).value();
        for (auto& sprite : desc.sprites) {
            sprite = reader.readFixedString(10).value();
        }
        list.m_entries.push_back(std::move(desc));
    }
    return list;
}

const MonsterDesc* MonsterList::byId(std::size_t id) const {
    if (id == 0 || id > m_entries.size()) {
        return nullptr;
    }
    return &m_entries[id - 1];
}

Result<ChestList> ChestList::parse(std::span<const std::byte> bytes) {
    constexpr std::size_t kChestSize = 36;
    const std::string source = "dchest.bin";
    BinaryReader reader(bytes, source);
    const auto count = recordCount(reader, bytes, kChestSize, source);
    if (!count) {
        return count.error();
    }
    ChestList list;
    list.m_entries.reserve(count.value());
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        ChestDesc desc;
        desc.name = reader.readFixedString(32).value();
        desc.columns = reader.read<std::uint8_t>().value();
        desc.rows = reader.read<std::uint8_t>().value();
        desc.picture = reader.read<std::uint16_t>().value();
        list.m_entries.push_back(std::move(desc));
    }
    return list;
}

} // namespace mm6r::data
