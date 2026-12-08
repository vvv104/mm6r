#pragma once

// Writes a data::DlvMap in the *.dlv layout (mm6r/data/dlv.h), for parser
// tests on synthetic maps. Run-time fields are written as zero.

#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"

#include <cstdint>
#include <cstring>
#include <vector>

#include "support/blv_writer.h"

namespace mm6r::test {

// Bytes the door arrays of `doors` take: the BLV door data size.
inline std::uint32_t dlvDoorDataSize(const std::vector<data::DlvDoor>& doors) {
    std::size_t entries = 0;
    for (const auto& door : doors) {
        entries += door.vertices.size() + door.faces.size() + door.sectors.size() +
                   door.textureDeltaU.size() + door.textureDeltaV.size() + door.xOffsets.size() +
                   door.yOffsets.size() + door.zOffsets.size();
    }
    return static_cast<std::uint32_t>(2 * entries);
}

// Monsters, objects and chests, stored alike in *.dlv and *.ddm.
inline void writeThings(ByteWriter& out, const std::vector<data::DlvMonster>& monsters,
                        const std::vector<data::DlvObject>& objects,
                        const std::vector<data::DlvChest>& chests) {
    out.put(static_cast<std::uint32_t>(monsters.size()));
    for (const auto& monster : monsters) {
        auto raw = monster.raw;
        for (std::size_t i = 0; i < 32; ++i) {
            raw[i] = i < monster.name.size() ? static_cast<std::byte>(monster.name[i]) : std::byte{0};
        }
        const auto field = [&raw](std::size_t offset, auto value) {
            std::memcpy(raw.data() + offset, &value, sizeof(value));
        };
        field(0x28, monster.hitPoints);
        field(0x34, monster.kind);
        field(0x3E, monster.hostility);
        field(0x78, monster.radius);
        field(0x7A, monster.height);
        for (std::size_t i = 0; i < 3; ++i) {
            field(0x7E + (2 * i), monster.position[i]);
            field(0x92 + (2 * i), monster.startPosition[i]);
        }
        field(0x8A, monster.yaw);
        field(0x8E, monster.sector);
        field(0xA0, monster.aiState);
        field(0xA4, monster.carried);
        out.bytes({raw.begin(), raw.end()});
    }
    out.put(static_cast<std::uint32_t>(objects.size()));
    for (const auto& object : objects) {
        out.bytes({object.raw.begin(), object.raw.end()});
    }
    out.put(static_cast<std::uint32_t>(chests.size()));
    for (const auto& chest : chests) {
        out.put(chest.type);
        out.put(chest.flags);
        out.bytes({chest.items.begin(), chest.items.end()});
        for (const auto cell : chest.inventory) {
            out.put(cell);
        }
    }
}

inline std::vector<std::byte> writeDlv(const data::DlvMap& map) {
    ByteWriter out;
    out.bytes({map.header.begin(), map.header.end()});
    writeThings(out, map.monsters, map.objects, map.chests);
    for (const auto& door : map.doors) {
        out.put(door.attributes);
        out.put(door.id);
        out.put(door.timeSinceTriggered);
        for (const auto d : door.direction) {
            out.put(d);
        }
        out.put(door.moveLength);
        out.put(door.openSpeed);
        out.put(door.closeSpeed);
        out.zeros(32);
        out.put(static_cast<std::uint16_t>(door.vertices.size()));
        out.put(static_cast<std::uint16_t>(door.faces.size()));
        out.put(static_cast<std::uint16_t>(door.sectors.size()));
        out.put(static_cast<std::uint16_t>(door.xOffsets.size()));
        out.put(door.state);
        out.zeros(2);
    }
    for (const auto& door : map.doors) {
        for (const auto* list : {&door.vertices, &door.faces, &door.sectors}) {
            for (const auto v : *list) {
                out.put(v);
            }
        }
        for (const auto* list :
             {&door.textureDeltaU, &door.textureDeltaV, &door.xOffsets, &door.yOffsets, &door.zOffsets}) {
            for (const auto v : *list) {
                out.put(v);
            }
        }
    }
    out.bytes({map.eventVariables.begin(), map.eventVariables.end()});
    out.bytes({map.time.begin(), map.time.end()});
    return out.take();
}

inline std::vector<std::byte> writeDdm(const data::DdmMap& map) {
    ByteWriter out;
    out.bytes({map.header.begin(), map.header.end()});
    writeThings(out, map.monsters, map.objects, map.chests);
    out.bytes({map.eventVariables.begin(), map.eventVariables.end()});
    out.bytes({map.time.begin(), map.time.end()});
    return out.take();
}

} // namespace mm6r::test
