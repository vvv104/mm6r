#pragma once

#include "mm6r/core/mapped_file.h"
#include "mm6r/core/result.h"
#include "mm6r/core/vfs.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// One file stored in a LOD archive.
struct LodEntry {
    std::string name;
    std::string directory;    // name of the directory the entry belongs to
    std::uint64_t offset = 0; // absolute offset of the data in the archive
    std::uint32_t size = 0;
    bool patched = false; // from the archive laid over this one (LodArchive::overlay)
};

// LOD archive of the original game (games.lod, icons.lod, bitmaps.lod,
// sprites.lod...). Layout, little-endian:
//
//   0x000  "LOD\0"
//   0x004  version, char[80] ("MMVI", "GameMMVI")
//   0x054  description, char[80]
//   0x0A4  u32 unknownA4 (100 in every MM6 archive)
//   0x0A8  u32 unknownA8 (0)
//   0x0AC  u32 directory count
//   0x100  directories, 32 bytes each:
//            char[16] name, u32 offset, u32 size, u32 unknown, u16 entry count, u16 unknown
//   <directory offset>  entries, 32 bytes each:
//            char[16] name, u32 offset (relative to the directory), u32 size, u32 unknown, u32 unknown
//
// Source: observed on the MM6 archives; every entry lies inside its directory.
// Entry contents are returned as stored; decoding them is up to the caller.
class LodArchive {
public:
    // Maps the file into memory and reads its directories.
    static core::Result<LodArchive> open(const std::filesystem::path& path);

    // Reads an archive held in memory; `source` names it in errors.
    static core::Result<LodArchive> fromBytes(std::vector<std::byte> bytes, std::string source);

    // Lays `patch` over this archive (GrayFace's "00 patch.<name>.lod", ADR-0018):
    // each of its entries takes the place of the entry of the same name, ignoring
    // case, or is added after the others; the patch lives as long as this archive.
    void overlay(LodArchive patch);

    [[nodiscard]] const std::string& version() const noexcept { return m_version; }
    [[nodiscard]] const std::string& description() const noexcept { return m_description; }
    [[nodiscard]] std::span<const LodEntry> entries() const noexcept { return m_entries; }

    // Entry by name, ignoring ASCII case.
    [[nodiscard]] const LodEntry* find(std::string_view name) const;

    // Stored bytes of an entry; valid while the archive lives.
    [[nodiscard]] std::span<const std::byte> data(const LodEntry& entry) const;
    [[nodiscard]] core::Result<std::span<const std::byte>> data(std::string_view name) const;

private:
    LodArchive() = default;
    core::Result<void> parse(std::span<const std::byte> bytes);

    std::string m_source;
    std::optional<core::MappedFile> m_file;
    std::vector<std::byte> m_memory;
    std::span<const std::byte> m_bytes;
    std::string m_version;
    std::string m_description;
    std::vector<LodEntry> m_entries;
    std::shared_ptr<const LodArchive> m_patch;
};

// The archive at `path` of the game's files (as "data/games.lod"), with GrayFace's
// patch beside it laid over it when the player has it ("data/00 patch.games.lod",
// ADR-0018); without the patch, the archive as it is.
[[nodiscard]] core::Result<LodArchive> openGameArchive(const core::Vfs& vfs, std::string_view path);

} // namespace mm6r::data
