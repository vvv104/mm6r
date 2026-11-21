#pragma once

// Internal: records that indoor (*.blv) and outdoor (*.odm) maps store alike.

#include "mm6r/data/blv.h"

#include <cstddef>
#include <vector>

#include "record_reader.h"

namespace mm6r::data::detail {

inline constexpr std::size_t kDecorationSize = 28;
inline constexpr std::size_t kDecorationNameSize = 32;
inline constexpr std::size_t kBspNodeSize = 8;
inline constexpr std::size_t kSpawnSize = 20;

// u32 count, 28-byte records, then a 32-byte name per decoration.
inline std::vector<BlvDecoration> readDecorations(RecordReader& in) {
    std::vector<BlvDecoration> decorations(in.count(kDecorationSize + kDecorationNameSize, "decoration"));
    for (auto& deco : decorations) {
        deco.description = in.get<std::uint16_t>();
        deco.flags = in.get<std::uint16_t>();
        for (auto& p : deco.position) {
            p = in.get<std::int32_t>();
        }
        deco.rotation = in.get<std::int32_t>();
        for (auto& u : deco.unknown14) {
            u = in.get<std::uint16_t>();
        }
    }
    for (auto& deco : decorations) {
        deco.name = in.text(kDecorationNameSize);
    }
    return decorations;
}

// u32 count, 8-byte nodes.
inline std::vector<BlvBspNode> readBspNodes(RecordReader& in) {
    std::vector<BlvBspNode> nodes(in.count(kBspNodeSize, "BSP node"));
    for (auto& node : nodes) {
        node.front = in.get<std::int16_t>();
        node.back = in.get<std::int16_t>();
        node.coplanarOffset = in.get<std::int16_t>();
        node.coplanarCount = in.get<std::int16_t>();
    }
    return nodes;
}

// u32 count, 20-byte spawn points.
inline std::vector<BlvSpawn> readSpawns(RecordReader& in) {
    std::vector<BlvSpawn> spawns(in.count(kSpawnSize, "spawn"));
    for (auto& spawn : spawns) {
        for (auto& p : spawn.position) {
            p = in.get<std::int32_t>();
        }
        spawn.radius = in.get<std::uint16_t>();
        spawn.kind = in.get<std::uint16_t>();
        spawn.index = in.get<std::uint16_t>();
        spawn.attributes = in.get<std::uint16_t>();
    }
    return spawns;
}

} // namespace mm6r::data::detail
