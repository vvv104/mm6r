#pragma once

// Writes dsft.bin, ddeclist.bin and dmonlist.bin bytes (layouts in
// mm6r/data/sprite_frames.h and mm6r/data/object_lists.h) for tests on
// synthetic tables.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "support/lod_builder.h"

namespace mm6r::test {

inline void putText(std::vector<std::byte>& out, std::size_t at, std::string_view text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        out[at + i] = static_cast<std::byte>(text[i]);
    }
}

struct SpriteFrameSpec {
    std::string group; // on the first frame of a group only
    std::string sprite;
    std::uint16_t flags = 0;
    std::int32_t scale = 0x10000;
    std::int16_t palette = 0;
    std::int16_t time = 0;
};

// dsft.bin; the group index is built from the frames with a group name.
inline std::vector<std::byte> spriteFrameTable(const std::vector<SpriteFrameSpec>& frames) {
    std::vector<std::uint16_t> groups;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (!frames[i].group.empty()) {
            groups.push_back(static_cast<std::uint16_t>(i));
        }
    }
    const auto lower = [](std::string text) {
        std::ranges::transform(text, text.begin(), [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        });
        return text;
    };
    std::ranges::sort(groups, {}, [&](std::uint16_t f) { return lower(frames[f].group); });
    std::vector<std::byte> out(8 + (56 * frames.size()) + (2 * groups.size()));
    LodBuilder::write32(out, 0, static_cast<std::uint32_t>(frames.size()));
    LodBuilder::write32(out, 4, static_cast<std::uint32_t>(groups.size()));
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::size_t at = 8 + (56 * i);
        putText(out, at, frames[i].group);
        putText(out, at + 12, frames[i].sprite);
        LodBuilder::write32(out, at + 40, static_cast<std::uint32_t>(frames[i].scale));
        LodBuilder::write16(out, at + 44, frames[i].flags);
        LodBuilder::write16(out, at + 48, static_cast<std::uint16_t>(frames[i].palette));
        LodBuilder::write16(out, at + 52, static_cast<std::uint16_t>(frames[i].time));
    }
    for (std::size_t g = 0; g < groups.size(); ++g) {
        LodBuilder::write16(out, 8 + (56 * frames.size()) + (2 * g), groups[g]);
    }
    return out;
}

struct DecorationSpec {
    std::string name;
    std::uint16_t spriteFrame = 0;
    std::uint16_t flags = 0;
    std::int16_t lightRadius = 0;
    std::uint16_t height = 0;
    std::uint16_t radius = 0;
    std::int16_t sound = 0;
};

inline std::vector<std::byte> decorationList(const std::vector<DecorationSpec>& entries) {
    std::vector<std::byte> out(4 + (80 * entries.size()));
    LodBuilder::write32(out, 0, static_cast<std::uint32_t>(entries.size()));
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const std::size_t at = 4 + (80 * i);
        putText(out, at, entries[i].name);
        LodBuilder::write16(out, at + 66, entries[i].height);
        LodBuilder::write16(out, at + 68, entries[i].radius);
        LodBuilder::write16(out, at + 70, static_cast<std::uint16_t>(entries[i].lightRadius));
        LodBuilder::write16(out, at + 72, entries[i].spriteFrame);
        LodBuilder::write16(out, at + 74, entries[i].flags);
        LodBuilder::write16(out, at + 76, static_cast<std::uint16_t>(entries[i].sound));
    }
    return out;
}

struct MonsterSpec {
    std::string name;
    std::string standing; // sprite group of the standing pose
    std::uint16_t height = 0;
    std::uint16_t radius = 0;
    std::array<std::uint16_t, 4> sounds{}; // attack, death, hit, fidget
};

inline std::vector<std::byte> monsterList(const std::vector<MonsterSpec>& entries) {
    std::vector<std::byte> out(4 + (148 * entries.size()));
    LodBuilder::write32(out, 0, static_cast<std::uint32_t>(entries.size()));
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const std::size_t at = 4 + (148 * i);
        LodBuilder::write16(out, at, entries[i].height);
        LodBuilder::write16(out, at + 2, entries[i].radius);
        for (std::size_t s = 0; s < 4; ++s) {
            LodBuilder::write16(out, at + 8 + (2 * s), entries[i].sounds[s]);
        }
        putText(out, at + 16, entries[i].name);
        putText(out, at + 48, entries[i].standing);
    }
    return out;
}

struct TileSpec {
    std::string texture;
    std::uint16_t tileSet = 0;
    std::uint16_t attributes = 0;
};

inline std::vector<std::byte> tileTableOf(const std::vector<TileSpec>& tiles) {
    std::vector<std::byte> out(4 + (26 * tiles.size()));
    LodBuilder::write32(out, 0, static_cast<std::uint32_t>(tiles.size()));
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        const std::size_t at = 4 + (26 * i);
        putText(out, at, tiles[i].texture);
        LodBuilder::write16(out, at + 20, tiles[i].tileSet);
        LodBuilder::write16(out, at + 24, tiles[i].attributes);
    }
    return out;
}

// dtile.bin with the given texture names (tile set, section, attributes 0).
inline std::vector<std::byte> tileTable(const std::vector<std::string>& textures) {
    std::vector<TileSpec> tiles;
    for (const auto& texture : textures) {
        tiles.push_back({.texture = texture});
    }
    return tileTableOf(tiles);
}

} // namespace mm6r::test
