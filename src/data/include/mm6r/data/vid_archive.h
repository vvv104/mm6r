#pragma once

#include "mm6r/core/mapped_file.h"
#include "mm6r/core/result.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// One video stored in a VID archive.
struct VidEntry {
    std::string name;         // without extension ("Stables")
    std::uint64_t offset = 0; // absolute offset of the video in the archive
    std::uint64_t size = 0;
};

// VID archive of the original game (anims/anims1.vid, anims2.vid): the
// Smacker videos of houses, dungeon entrances and cut scenes. Layout,
// little-endian:
//
//   0x000  u32 entry count
//   0x004  entries, 44 bytes each: char[40] name (NUL, then the extension
//          "smk" in some), u32 offset of the video
//
// A video runs up to the offset of the next entry, the last one to the end
// of the file. Source: observed on both MM6 archives (03-data-formats.md).
class VidArchive {
public:
    // Maps the file into memory and reads its entries.
    static core::Result<VidArchive> open(const std::filesystem::path& path);
    // Reads an archive held in memory; `source` names it in errors.
    static core::Result<VidArchive> fromBytes(std::vector<std::byte> bytes, std::string source);

    [[nodiscard]] std::span<const VidEntry> entries() const noexcept { return m_entries; }
    // Entry by name, ignoring ASCII case.
    [[nodiscard]] const VidEntry* find(std::string_view name) const;
    // Bytes of a video (a Smacker file); valid while the archive lives.
    [[nodiscard]] std::span<const std::byte> data(const VidEntry& entry) const;

private:
    VidArchive() = default;
    core::Result<void> parse(std::span<const std::byte> bytes);

    std::string m_source;
    std::optional<core::MappedFile> m_file;
    std::vector<std::byte> m_memory;
    std::span<const std::byte> m_bytes;
    std::vector<VidEntry> m_entries;
};

} // namespace mm6r::data
