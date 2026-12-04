#include "mm6r/data/snd_archive.h"

#include "mm6r/data/lod_entry.h"

#include <algorithm>
#include <format>
#include <utility>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kEntryBytes = 52;
constexpr std::size_t kNameBytes = 40;

std::uint32_t u32At(std::span<const std::byte> bytes, std::size_t at) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(bytes[at + i]) << (8U * i);
    }
    return value;
}

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

} // namespace

Result<SndArchive> SndArchive::open(const std::filesystem::path& path) {
    auto file = core::MappedFile::open(path);
    if (!file) {
        return file.error();
    }
    SndArchive archive;
    archive.m_source = path.filename().generic_string();
    archive.m_file = std::move(file).value();
    if (auto parsed = archive.parse(archive.m_file->bytes()); !parsed) {
        return parsed.error();
    }
    return archive;
}

Result<SndArchive> SndArchive::fromBytes(std::vector<std::byte> bytes, std::string source) {
    SndArchive archive;
    archive.m_source = std::move(source);
    archive.m_memory = std::move(bytes);
    if (auto parsed = archive.parse(archive.m_memory); !parsed) {
        return parsed.error();
    }
    return archive;
}

Result<void> SndArchive::parse(std::span<const std::byte> bytes) {
    if (bytes.size() < 4) {
        return makeError("too short for a SND archive", m_source);
    }
    const std::size_t count = u32At(bytes, 0);
    if (count > (bytes.size() - 4) / kEntryBytes) {
        return makeError("the entries run past the end", m_source);
    }
    std::vector<SndEntry> entries;
    entries.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t at = 4 + (i * kEntryBytes);
        SndEntry entry;
        for (std::size_t c = 0; c < kNameBytes && bytes[at + c] != std::byte{0}; ++c) {
            entry.name += static_cast<char>(bytes[at + c]);
        }
        entry.offset = u32At(bytes, at + kNameBytes);
        entry.size = u32At(bytes, at + kNameBytes + 4);
        entry.unpackedSize = u32At(bytes, at + kNameBytes + 8);
        if (std::size_t{entry.offset} + entry.size > bytes.size()) {
            return makeError("a sound outside the archive", std::format("{}: {}", m_source, entry.name));
        }
        entries.push_back(std::move(entry));
    }
    m_bytes = bytes;
    m_entries = std::move(entries);
    return {};
}

const SndEntry* SndArchive::find(std::string_view name) const {
    const auto found = std::ranges::find_if(m_entries, [name](const SndEntry& entry) {
        return std::ranges::equal(entry.name, name, {}, lowerAscii, lowerAscii);
    });
    return found == m_entries.end() ? nullptr : &*found;
}

Result<std::vector<std::byte>> SndArchive::wave(const SndEntry& entry) const {
    const auto stored = m_bytes.subspan(entry.offset, entry.size);
    if (entry.size == entry.unpackedSize) {
        return std::vector<std::byte>(stored.begin(), stored.end());
    }
    return inflate(stored, entry.unpackedSize, std::format("{}: {}", m_source, entry.name));
}

} // namespace mm6r::data
