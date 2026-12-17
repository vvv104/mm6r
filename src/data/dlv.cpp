#include "mm6r/data/dlv.h"

#include "mm6r/data/ddm.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "record_reader.h"

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kMonsterSize = 548;
constexpr std::size_t kMonsterNameSize = 32;

template <typename T>
T fieldAt(std::span<const std::byte> record, std::size_t offset) {
    T value{};
    std::memcpy(&value, record.data() + offset, sizeof(T));
    return value;
}

template <typename T>
void putAt(std::span<std::byte> record, std::size_t offset, T value) {
    std::memcpy(record.data() + offset, &value, sizeof(T));
}

// `bits` into `bytes`, the high bit of each first; the rest of them cleared.
void putBits(std::span<std::byte> bytes, const std::vector<bool>& bits) {
    std::ranges::fill(bytes, std::byte{0});
    for (std::size_t i = 0; i < std::min(bits.size(), bytes.size() * 8); ++i) {
        if (bits[i]) {
            bytes[i / 8] |= static_cast<std::byte>(0x80U >> (i % 8));
        }
    }
}

constexpr std::uint32_t kCornered = 0x20000;
constexpr std::uint32_t kSeen = 0x8000;
constexpr std::size_t kTreasure = 0x36; // chance, gold dice and sides, item level and kind
constexpr std::size_t kTreasureSize = 5;
constexpr std::size_t kMonsterSpells = 0xC4;
constexpr std::size_t kMonsterSpellSize = 16;

// The fields of a monster record that are understood (see dlv.h).
void decodeMonster(DlvMonster& monster) {
    const std::span<const std::byte> r(monster.raw);
    monster.hitPoints = fieldAt<std::int16_t>(r, 0x28);
    monster.kind = fieldAt<std::uint8_t>(r, 0x34);
    monster.hostility = fieldAt<std::uint8_t>(r, 0x3E);
    monster.cornered = (fieldAt<std::uint32_t>(r, 0x24) & kCornered) != 0;
    monster.seen = (fieldAt<std::uint32_t>(r, 0x24) & kSeen) != 0;
    monster.radius = fieldAt<std::uint16_t>(r, 0x78);
    monster.height = fieldAt<std::uint16_t>(r, 0x7A);
    for (std::size_t i = 0; i < 3; ++i) {
        monster.position[i] = fieldAt<std::int16_t>(r, 0x7E + (2 * i));
        monster.startPosition[i] = fieldAt<std::int16_t>(r, 0x92 + (2 * i));
    }
    monster.yaw = fieldAt<std::uint16_t>(r, 0x8A);
    monster.sector = fieldAt<std::int16_t>(r, 0x8E);
    monster.aiState = fieldAt<std::uint16_t>(r, 0xA0);
    monster.carried = fieldAt<std::int16_t>(r, 0xA4);
    for (std::size_t i = 0; i < monster.spells.size(); ++i) {
        const std::size_t at = kMonsterSpells + (i * kMonsterSpellSize);
        monster.spells.at(i) = {.expires = fieldAt<std::int64_t>(r, at),
                                .power = fieldAt<std::int16_t>(r, at + 8),
                                .mastery = fieldAt<std::int16_t>(r, at + 10)};
    }
}

// The other way round, over the record as it was.
std::array<std::byte, kMonsterSize> encodeMonster(const DlvMonster& monster) {
    auto record = monster.raw;
    const std::span<std::byte> r(record);
    // What stands behind the name's end stays as it was.
    const auto length = std::min(monster.name.size(), kMonsterNameSize - 1);
    std::memcpy(r.data(), monster.name.data(), length);
    r[length] = std::byte{0};
    putAt(r, 0x28, monster.hitPoints);
    putAt(r, 0x34, monster.kind);
    putAt(r, 0x3E, monster.hostility);
    auto flags = fieldAt<std::uint32_t>(r, 0x24);
    flags = monster.cornered ? flags | kCornered : flags & ~kCornered;
    putAt(r, 0x24, monster.seen ? flags | kSeen : flags & ~kSeen);
    putAt(r, 0x78, monster.radius);
    putAt(r, 0x7A, monster.height);
    for (std::size_t i = 0; i < 3; ++i) {
        putAt(r, 0x7E + (2 * i), monster.position.at(i));
        putAt(r, 0x92 + (2 * i), monster.startPosition.at(i));
    }
    putAt(r, 0x8A, monster.yaw);
    putAt(r, 0x8E, monster.sector);
    putAt(r, 0xA0, monster.aiState);
    putAt(r, 0xA4, monster.carried);
    if (monster.bare) {
        std::ranges::fill(r.subspan(kTreasure, kTreasureSize), std::byte{0});
    }
    for (std::size_t i = 0; i < monster.spells.size(); ++i) {
        const std::size_t at = kMonsterSpells + (i * kMonsterSpellSize);
        const auto& spell = monster.spells.at(i);
        putAt(r, at, spell.expires);
        putAt(r, at + 8, spell.power);
        putAt(r, at + 10, spell.mastery);
    }
    return record;
}

void decodeObject(DlvObject& object) {
    const std::span<const std::byte> r(object.raw);
    object.kind = fieldAt<std::uint16_t>(r, 0);
    object.descriptor = fieldAt<std::uint16_t>(r, 2);
    for (std::size_t i = 0; i < 3; ++i) {
        object.position[i] = fieldAt<std::int32_t>(r, 4 + (4 * i));
    }
    object.sector = fieldAt<std::int16_t>(r, 28);
    object.item = fieldAt<std::int32_t>(r, 36);
}

std::array<std::byte, 100> encodeObject(const DlvObject& object) {
    auto record = object.raw;
    const std::span<std::byte> r(record);
    putAt(r, 0, object.kind);
    putAt(r, 2, object.descriptor);
    for (std::size_t i = 0; i < 3; ++i) {
        putAt(r, 4 + (4 * i), object.position.at(i));
    }
    putAt(r, 28, object.sector);
    putAt(r, 36, object.item);
    return record;
}

constexpr std::size_t kObjectSize = 100;
constexpr std::size_t kChestSize = 4204;
constexpr std::size_t kDoorSize = 80;

template <std::size_t N>
void readRaw(RecordReader& in, std::array<std::byte, N>& out) {
    const auto bytes = in.bytes(N);
    if (bytes.size() == N) {
        std::ranges::copy(bytes, out.begin());
    }
}

template <typename T>
std::vector<T> readList(RecordReader& in, std::size_t count) {
    std::vector<T> values(count);
    for (auto& v : values) {
        v = in.get<T>();
    }
    return values;
}

struct DoorCounts {
    std::uint16_t vertices = 0;
    std::uint16_t faces = 0;
    std::uint16_t sectors = 0;
    std::uint16_t offsets = 0;
};

DoorCounts readDoor(RecordReader& in, DlvDoor& door) {
    door.attributes = in.get<std::uint32_t>();
    door.id = in.get<std::uint32_t>();
    door.timeSinceTriggered = in.get<std::uint32_t>();
    for (auto& d : door.direction) {
        d = in.get<std::int32_t>();
    }
    door.moveLength = in.get<std::int32_t>();
    door.openSpeed = in.get<std::int32_t>();
    door.closeSpeed = in.get<std::int32_t>();
    in.skip(32); // run-time pointers
    DoorCounts counts;
    counts.vertices = in.get<std::uint16_t>();
    counts.faces = in.get<std::uint16_t>();
    counts.sectors = in.get<std::uint16_t>();
    counts.offsets = in.get<std::uint16_t>();
    door.state = in.get<std::uint16_t>();
    in.skip(2);
    return counts;
}

void readDoorData(RecordReader& in, DlvDoor& door, const DoorCounts& counts) {
    door.vertices = readList<std::uint16_t>(in, counts.vertices);
    door.faces = readList<std::uint16_t>(in, counts.faces);
    door.sectors = readList<std::uint16_t>(in, counts.sectors);
    door.textureDeltaU = readList<std::int16_t>(in, counts.faces);
    door.textureDeltaV = readList<std::int16_t>(in, counts.faces);
    door.xOffsets = readList<std::int16_t>(in, counts.offsets);
    door.yOffsets = readList<std::int16_t>(in, counts.offsets);
    door.zOffsets = readList<std::int16_t>(in, counts.offsets);
}

bool allBelow(const std::vector<std::uint16_t>& ids, std::size_t limit) {
    return std::ranges::all_of(ids, [limit](std::uint16_t id) { return id < limit; });
}

std::optional<std::string> checkDoors(const DlvMap& map, const BlvMap& geometry) {
    for (std::size_t i = 0; i < map.doors.size(); ++i) {
        const auto& door = map.doors[i];
        if (!allBelow(door.vertices, geometry.vertices.size())) {
            return std::format("door {} refers to a missing vertex", i);
        }
        if (!allBelow(door.faces, geometry.faces.size())) {
            return std::format("door {} refers to a missing face", i);
        }
        if (!allBelow(door.sectors, geometry.sectors.size())) {
            return std::format("door {} refers to a missing sector", i);
        }
    }
    return std::nullopt;
}

// Monsters, objects and chests, stored alike in *.dlv and *.ddm.
void readThings(RecordReader& in, std::vector<DlvMonster>& monsters, std::vector<DlvObject>& objects,
                std::vector<DlvChest>& chests) {
    monsters.resize(in.count(kMonsterSize, "monster"));
    for (auto& monster : monsters) {
        readRaw(in, monster.raw);
        const auto* text = reinterpret_cast<const char*>(monster.raw.data());
        monster.name.assign(text, std::find(text, text + kMonsterNameSize, '\0'));
        decodeMonster(monster);
    }
    objects.resize(in.count(kObjectSize, "object"));
    for (auto& object : objects) {
        readRaw(in, object.raw);
        decodeObject(object);
    }
    chests.resize(in.count(kChestSize, "chest"));
    for (auto& chest : chests) {
        chest.type = in.get<std::uint16_t>();
        chest.flags = in.get<std::uint16_t>();
        readRaw(in, chest.items);
        for (auto& cell : chest.inventory) {
            cell = in.get<std::int16_t>();
        }
    }
}

// The bytes of records one after another.
class RecordWriter {
public:
    template <typename T>
    void put(T value) {
        const auto at = m_bytes.size();
        m_bytes.resize(at + sizeof(T));
        std::memcpy(m_bytes.data() + at, &value, sizeof(T));
    }
    void bytes(std::span<const std::byte> bytes) {
        m_bytes.insert(m_bytes.end(), bytes.begin(), bytes.end());
    }
    template <typename T>
    void list(const std::vector<T>& values) {
        for (const auto value : values) {
            put(value);
        }
    }
    std::vector<std::byte> take() { return std::move(m_bytes); }

private:
    std::vector<std::byte> m_bytes;
};

void writeThings(RecordWriter& out, std::span<const DlvMonster> monsters, std::span<const DlvObject> objects,
                 std::span<const DlvChest> chests) {
    out.put(static_cast<std::uint32_t>(monsters.size()));
    for (const auto& monster : monsters) {
        out.bytes(encodeMonster(monster));
    }
    out.put(static_cast<std::uint32_t>(objects.size()));
    for (const auto& object : objects) {
        out.bytes(encodeObject(object));
    }
    out.put(static_cast<std::uint32_t>(chests.size()));
    for (const auto& chest : chests) {
        out.put(chest.type);
        out.put(chest.flags);
        out.bytes(chest.items);
        for (const auto cell : chest.inventory) {
            out.put(cell);
        }
    }
}

std::array<std::byte, kDoorSize> encodeDoor(const DlvDoor& door) {
    auto record = door.raw;
    const std::span<std::byte> r(record);
    putAt(r, 0, door.attributes);
    putAt(r, 4, door.id);
    putAt(r, 8, door.timeSinceTriggered);
    for (std::size_t i = 0; i < door.direction.size(); ++i) {
        putAt(r, 12 + (4 * i), door.direction.at(i));
    }
    putAt(r, 24, door.moveLength);
    putAt(r, 28, door.openSpeed);
    putAt(r, 32, door.closeSpeed);
    putAt(r, 68, static_cast<std::uint16_t>(door.vertices.size()));
    putAt(r, 70, static_cast<std::uint16_t>(door.faces.size()));
    putAt(r, 72, static_cast<std::uint16_t>(door.sectors.size()));
    putAt(r, 74, static_cast<std::uint16_t>(door.xOffsets.size()));
    putAt(r, 76, door.state);
    return record;
}

} // namespace

std::vector<std::byte> writeDlv(const DlvMap& map) {
    RecordWriter out;
    out.bytes(map.header);
    writeThings(out, map.monsters, map.objects, map.chests);
    for (const auto& door : map.doors) {
        out.bytes(encodeDoor(door));
    }
    for (const auto& door : map.doors) {
        out.list(door.vertices);
        out.list(door.faces);
        out.list(door.sectors);
        out.list(door.textureDeltaU);
        out.list(door.textureDeltaV);
        out.list(door.xOffsets);
        out.list(door.yOffsets);
        out.list(door.zOffsets);
    }
    out.bytes(map.eventVariables);
    out.bytes(map.time);
    return out.take();
}

std::vector<std::byte> writeDdm(const DdmMap& map) {
    RecordWriter out;
    out.bytes(map.header);
    writeThings(out, map.monsters, map.objects, map.chests);
    out.bytes(map.eventVariables);
    out.bytes(map.time);
    return out.take();
}

static_assert(sizeof(SavedItem) == DlvChest::kItemSize);

SavedItem chestItem(const DlvChest& chest, std::size_t slot) {
    return fieldAt<SavedItem>(chest.items, slot * DlvChest::kItemSize);
}

void setChestItem(DlvChest& chest, std::size_t slot, const SavedItem& item) {
    putAt(std::span<std::byte>(chest.items), slot * DlvChest::kItemSize, item);
}

namespace {

constexpr std::size_t kObjectItem = 36;

} // namespace

SavedItem objectItem(const DlvObject& object) {
    auto item = fieldAt<SavedItem>(object.raw, kObjectItem);
    item.number = object.item;
    return item;
}

void setObjectItem(DlvObject& object, const SavedItem& item) {
    object.item = item.number;
    putAt(std::span<std::byte>(object.raw), kObjectItem, item);
}

std::vector<std::int32_t> chestItems(const DlvChest& chest) {
    constexpr std::size_t kItemSize = 28;
    std::vector<std::int32_t> items;
    for (std::size_t at = 0; at + kItemSize <= chest.items.size(); at += kItemSize) {
        items.push_back(fieldAt<std::int32_t>(std::span<const std::byte>(chest.items), at));
    }
    return items;
}

Result<DlvMap> parseDlv(std::span<const std::byte> bytes, const BlvMap& geometry, const std::string& source) {
    RecordReader in(bytes, source);
    DlvMap map;

    readRaw(in, map.header);
    readThings(in, map.monsters, map.objects, map.chests);

    if (std::size_t{geometry.doorCount} * kDoorSize > bytes.size()) {
        return makeError(std::format("door count {} exceeds the data", geometry.doorCount), source);
    }
    map.doors.resize(geometry.doorCount);
    std::vector<DoorCounts> counts(map.doors.size());
    for (std::size_t i = 0; i < map.doors.size(); ++i) {
        if (const auto at = in.position(); at + kDoorSize <= bytes.size()) {
            std::ranges::copy(bytes.subspan(at, kDoorSize), map.doors[i].raw.begin());
        }
        counts[i] = readDoor(in, map.doors[i]);
    }
    const std::size_t doorDataStart = in.position();
    for (std::size_t i = 0; i < map.doors.size(); ++i) {
        readDoorData(in, map.doors[i], counts[i]);
    }
    if (!in.failed() && in.position() - doorDataStart != geometry.doorDataSize) {
        in.fail(std::format("door data takes {} bytes, the map says {}", in.position() - doorDataStart,
                            geometry.doorDataSize));
    }

    readRaw(in, map.eventVariables);
    readRaw(in, map.time);

    if (in.failed()) {
        return in.error();
    }
    if (!in.atEnd()) {
        return makeError(std::format("{} trailing bytes", bytes.size() - in.position()), source);
    }
    if (const auto problem = checkDoors(map, geometry)) {
        return makeError(*problem, source);
    }
    return map;
}

std::vector<bool> dlvSeenOutlines(const std::array<std::byte, 883>& header) {
    constexpr std::size_t kFirst = 8;
    static_assert(kFirst + (kDlvOutlineBits / 8) == 883);
    std::vector<bool> seen(kDlvOutlineBits);
    for (std::size_t i = 0; i < kDlvOutlineBits; ++i) {
        const auto byte = std::to_integer<unsigned>(header.at(kFirst + (i / 8)));
        seen[i] = ((byte >> (7U - (i % 8))) & 1U) != 0;
    }
    return seen;
}

void putDlvSeenOutlines(std::array<std::byte, 883>& header, const std::vector<bool>& seen) {
    constexpr std::size_t kFirst = 8;
    putBits(std::span(header).subspan(kFirst), seen);
}

namespace {

constexpr std::size_t kMadeOn = 4; // after how many times it was made

} // namespace

std::uint32_t mapMadeOn(std::span<const std::byte> header) {
    return header.size() >= kMadeOn + sizeof(std::uint32_t) ? fieldAt<std::uint32_t>(header, kMadeOn) : 0;
}

std::uint32_t timesMapMade(std::span<const std::byte> header) {
    return header.size() >= sizeof(std::uint32_t) ? fieldAt<std::uint32_t>(header, 0) : 0;
}

void putMapMade(std::span<std::byte> header, std::uint32_t times, std::uint32_t day) {
    putAt(header, 0, times);
    putAt(header, kMadeOn, day);
}

namespace {
constexpr std::size_t kSky = 8; // in the time of a map's state
constexpr std::size_t kSkySize = 12;
} // namespace

std::uint64_t mapLeftAt(std::span<const std::byte> time) {
    return time.size() >= sizeof(std::uint64_t) ? fieldAt<std::uint64_t>(time, 0) : 0;
}

void putMapLeftAt(std::span<std::byte> time, std::uint64_t ticks) {
    putAt(time, 0, ticks);
}

MapFog mapFog(std::span<const std::byte> time) {
    constexpr std::size_t kFog = 0x14;
    if (time.size() < kFog + 12) {
        return {};
    }
    return {.flags = fieldAt<std::uint32_t>(time, kFog),
            .start = fieldAt<std::int32_t>(time, kFog + 4),
            .end = fieldAt<std::int32_t>(time, kFog + 8)};
}

void putMapFog(std::span<std::byte> time, const MapFog& fog) {
    constexpr std::size_t kFog = 0x14;
    putAt(time, kFog, fog.flags);
    putAt(time, kFog + 4, fog.start);
    putAt(time, kFog + 8, fog.end);
}

std::string mapSky(std::span<const std::byte> time) {
    std::string sky;
    for (const auto byte : time.subspan(kSky, kSkySize)) {
        if (byte == std::byte{0}) {
            break;
        }
        sky += std::to_integer<char>(byte);
    }
    return sky;
}

void putMapSky(std::span<std::byte> time, std::string_view sky) {
    const auto field = time.subspan(kSky, kSkySize);
    std::ranges::fill(field, std::byte{0});
    // A zero ends the name.
    std::ranges::transform(sky.substr(0, kSkySize - 1), field.begin(),
                           [](char c) { return static_cast<std::byte>(c); });
}

void putDdmExploration(std::array<std::byte, 1944>& header, const DdmExploration& seen) {
    constexpr std::size_t kFirst = 8;
    constexpr std::size_t kBytes = kDdmExplorationCells * kDdmExplorationCells / 8;
    const std::span<std::byte> grids = std::span(header).subspan(kFirst);
    putBits(grids.first(kBytes), seen.full);
    putBits(grids.subspan(kBytes), seen.partial);
}

DdmExploration ddmExploration(const std::array<std::byte, 1944>& header) {
    constexpr std::size_t kFirst = 8;
    constexpr std::size_t kCells = kDdmExplorationCells * kDdmExplorationCells;
    constexpr std::size_t kBytes = kCells / 8;
    static_assert(kFirst + (2 * kBytes) == 1944);
    const auto grid = [&](std::size_t from) {
        std::vector<bool> cells(kCells);
        for (std::size_t i = 0; i < kCells; ++i) {
            const auto byte = std::to_integer<unsigned>(header.at(from + (i / 8)));
            cells[i] = ((byte >> (7U - (i % 8))) & 1U) != 0;
        }
        return cells;
    };
    return {.full = grid(kFirst), .partial = grid(kFirst + kBytes)};
}

Result<DdmMap> parseDdm(std::span<const std::byte> bytes, const std::string& source) {
    RecordReader in(bytes, source);
    DdmMap map;
    readRaw(in, map.header);
    readThings(in, map.monsters, map.objects, map.chests);
    readRaw(in, map.eventVariables);
    readRaw(in, map.time);
    if (in.failed()) {
        return in.error();
    }
    if (!in.atEnd()) {
        return makeError(std::format("{} trailing bytes", bytes.size() - in.position()), source);
    }
    return map;
}

namespace {

constexpr std::uint16_t kDoorOpen = 2;
constexpr float kFixedOne = 65536.0f;

} // namespace

std::vector<Vec3> startingVertexPositions(const BlvMap& geometry, const DlvMap* state) {
    std::vector<Vec3> positions;
    positions.reserve(geometry.vertices.size());
    for (const auto& v : geometry.vertices) {
        positions.emplace_back(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
    }
    if (state == nullptr) {
        return positions;
    }
    for (const auto& door : state->doors) {
        if (door.state != kDoorOpen || door.xOffsets.size() != door.vertices.size()) {
            continue;
        }
        const auto length = static_cast<float>(door.moveLength);
        const Vec3 shift(static_cast<float>(door.direction[0]) / kFixedOne * length,
                         static_cast<float>(door.direction[1]) / kFixedOne * length,
                         static_cast<float>(door.direction[2]) / kFixedOne * length);
        for (std::size_t i = 0; i < door.vertices.size(); ++i) {
            const auto id = door.vertices[i];
            if (id < positions.size()) {
                positions[id] =
                    Vec3(static_cast<float>(door.xOffsets[i]), static_cast<float>(door.yOffsets[i]),
                         static_cast<float>(door.zOffsets[i])) +
                    shift;
            }
        }
    }
    return positions;
}

} // namespace mm6r::data
