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

// One sound stored in a SND archive.
struct SndEntry {
    std::string name;               // "01archerA_attack"
    std::uint32_t offset = 0;       // absolute offset of its data in the archive
    std::uint32_t size = 0;         // of its data as stored
    std::uint32_t unpackedSize = 0; // of the WAV file
};

// SND archive of the original game (sounds/audio.snd): the WAV files of the
// sounds. Layout, little-endian:
//
//   0x000  u32 entry count
//   0x004  entries, 52 bytes each: char[40] name (NUL-padded), u32 offset
//          of the data, u32 its size, u32 the size of the WAV file
//
// Where the two sizes differ the data is a zlib stream of the WAV file.
// Source: observed on the MM6 archive (03-data-formats.md).
class SndArchive {
public:
    // Maps the file into memory and reads its entries.
    static core::Result<SndArchive> open(const std::filesystem::path& path);
    // Reads an archive held in memory; `source` names it in errors.
    static core::Result<SndArchive> fromBytes(std::vector<std::byte> bytes, std::string source);

    [[nodiscard]] std::span<const SndEntry> entries() const noexcept { return m_entries; }
    // Entry by name, ignoring ASCII case.
    [[nodiscard]] const SndEntry* find(std::string_view name) const;
    // The WAV file of a sound, unpacked.
    [[nodiscard]] core::Result<std::vector<std::byte>> wave(const SndEntry& entry) const;

private:
    SndArchive() = default;
    core::Result<void> parse(std::span<const std::byte> bytes);

    std::string m_source;
    std::optional<core::MappedFile> m_file;
    std::vector<std::byte> m_memory;
    std::span<const std::byte> m_bytes;
    std::vector<SndEntry> m_entries;
};

} // namespace mm6r::data
