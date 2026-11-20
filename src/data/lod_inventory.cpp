#include "mm6r/data/lod_inventory.h"

#include "mm6r/data/binary_reader.h"

#include <string>

namespace mm6r::data {

namespace {

constexpr std::size_t kHeaderSize = 48;
constexpr std::size_t kPaletteSize = 768;

std::string lowerAscii(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return out;
}

bool endsWith(std::string_view lowerName, std::string_view extension) {
    return lowerName.ends_with(extension);
}

void describeMap(std::span<const std::byte> bytes, const std::string& lowerName, LodEntryInfo& info) {
    if (endsWith(lowerName, ".blv") || endsWith(lowerName, ".odm")) {
        info.kind = LodEntryKind::Map;
    } else if (endsWith(lowerName, ".dlv") || endsWith(lowerName, ".ddm")) {
        info.kind = LodEntryKind::MapState;
    } else {
        return;
    }
    BinaryReader reader(bytes);
    if (reader.skip(4) && reader.remaining() >= 4) {
        info.unpackedSize = reader.read<std::uint32_t>().value();
    }
}

void describeHeaderEntry(std::span<const std::byte> bytes, const std::string& lowerName, bool textures,
                         LodEntryInfo& info) {
    if (bytes.size() < kHeaderSize) {
        return; // Unknown
    }
    BinaryReader reader(bytes);
    (void)reader.seek(16);
    const std::uint32_t pixelSize = reader.read<std::uint32_t>().value();
    const std::uint32_t dataSize = reader.read<std::uint32_t>().value();
    const std::uint16_t width = reader.read<std::uint16_t>().value();
    const std::uint16_t height = reader.read<std::uint16_t>().value();
    (void)reader.seek(40);
    const std::uint32_t unpackedSize = reader.read<std::uint32_t>().value();

    if (pixelSize != 0) {
        info.kind = LodEntryKind::Image;
        info.width = width;
        info.height = height;
        info.unpackedSize = unpackedSize != 0 ? unpackedSize : dataSize;
        info.key = (textures ? "tex/" : "ui/") + lowerName;
        return;
    }
    if (dataSize == 0 && bytes.size() == kHeaderSize + kPaletteSize) {
        info.kind = LodEntryKind::Palette;
        info.unpackedSize = static_cast<std::uint32_t>(kPaletteSize);
        return;
    }
    info.unpackedSize = unpackedSize != 0 ? unpackedSize : dataSize;
    if (endsWith(lowerName, ".txt")) {
        info.kind = LodEntryKind::TextTable;
    } else if (endsWith(lowerName, ".bin")) {
        info.kind = LodEntryKind::BinaryTable;
    } else if (endsWith(lowerName, ".evt")) {
        info.kind = LodEntryKind::Script;
    } else if (endsWith(lowerName, ".str")) {
        info.kind = LodEntryKind::Strings;
    } else {
        info.kind = LodEntryKind::File;
    }
}

} // namespace

std::string_view kindName(LodEntryKind kind) {
    switch (kind) {
    case LodEntryKind::Map:
        return "map";
    case LodEntryKind::MapState:
        return "map-state";
    case LodEntryKind::Image:
        return "image";
    case LodEntryKind::Palette:
        return "palette";
    case LodEntryKind::TextTable:
        return "text-table";
    case LodEntryKind::BinaryTable:
        return "binary-table";
    case LodEntryKind::Script:
        return "script";
    case LodEntryKind::Strings:
        return "strings";
    case LodEntryKind::Sprite:
        return "sprite";
    case LodEntryKind::File:
        return "file";
    case LodEntryKind::Unknown:
        return "unknown";
    }
    return "unknown";
}

std::vector<LodEntryInfo> describeEntries(const LodArchive& archive, std::string_view archiveName) {
    std::vector<LodEntryInfo> result;
    result.reserve(archive.entries().size());
    for (const LodEntry& entry : archive.entries()) {
        LodEntryInfo info;
        info.archive = std::string(archiveName);
        info.name = entry.name;
        info.storedSize = entry.size;

        const auto bytes = archive.data(entry);
        const std::string lowerName = lowerAscii(entry.name);
        const std::string directory = lowerAscii(entry.directory);
        if (directory == "maps") {
            describeMap(bytes, lowerName, info);
        } else if (directory == "chapter") {
            // new.lod, the running game's state: packed map states, other files raw.
            describeMap(bytes, lowerName, info);
            if (info.kind == LodEntryKind::Unknown) {
                info.kind = LodEntryKind::File;
                info.unpackedSize = entry.size;
            }
        } else if (directory == "icons" || directory == "bitmaps") {
            describeHeaderEntry(bytes, lowerName, directory == "bitmaps", info);
        } else if (directory.starts_with("sprites")) {
            info.kind = LodEntryKind::Sprite;
            info.key = "sprite/" + lowerName;
        }
        result.push_back(std::move(info));
    }
    return result;
}

} // namespace mm6r::data
