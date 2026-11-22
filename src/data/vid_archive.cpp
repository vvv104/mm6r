#include "mm6r/data/vid_archive.h"

#include <algorithm>
#include <format>
#include <utility>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kEntryBytes = 44;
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

Result<VidArchive> VidArchive::open(const std::filesystem::path& path) {
    auto file = core::MappedFile::open(path);
    if (!file) {
        return file.error();
    }
    VidArchive archive;
    archive.m_source = path.filename().generic_string();
    archive.m_file = std::move(file).value();
    if (auto parsed = archive.parse(archive.m_file->bytes()); !parsed) {
        return parsed.error();
    }
    return archive;
}

Result<VidArchive> VidArchive::fromBytes(std::vector<std::byte> bytes, std::string source) {
    VidArchive archive;
    archive.m_source = std::move(source);
    archive.m_memory = std::move(bytes);
    if (auto parsed = archive.parse(archive.m_memory); !parsed) {
        return parsed.error();
    }
    return archive;
}

Result<void> VidArchive::parse(std::span<const std::byte> bytes) {
    if (bytes.size() < 4) {
        return makeError("too short for a VID archive", m_source);
    }
    const std::size_t count = u32At(bytes, 0);
    if (count > (bytes.size() - 4) / kEntryBytes) {
        return makeError("the entries run past the end", m_source);
    }
    const std::size_t dataStart = 4 + (count * kEntryBytes);
    std::vector<VidEntry> entries;
    entries.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t at = 4 + (i * kEntryBytes);
        VidEntry entry;
        for (std::size_t c = 0; c < kNameBytes && bytes[at + c] != std::byte{0}; ++c) {
            entry.name += static_cast<char>(bytes[at + c]);
        }
        entry.offset = u32At(bytes, at + kNameBytes);
        if (entry.offset < dataStart || entry.offset > bytes.size() ||
            (!entries.empty() && entry.offset < entries.back().offset)) {
            return makeError("a video outside the archive or out of order",
                             std::format("{}: {}", m_source, entry.name));
        }
        entries.push_back(std::move(entry));
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto end = i + 1 < entries.size() ? entries[i + 1].offset : bytes.size();
        entries[i].size = end - entries[i].offset;
    }
    m_bytes = bytes;
    m_entries = std::move(entries);
    return {};
}

const VidEntry* VidArchive::find(std::string_view name) const {
    const auto found = std::ranges::find_if(m_entries, [name](const VidEntry& entry) {
        return std::ranges::equal(entry.name, name, {}, lowerAscii, lowerAscii);
    });
    return found == m_entries.end() ? nullptr : &*found;
}

std::span<const std::byte> VidArchive::data(const VidEntry& entry) const {
    return m_bytes.subspan(entry.offset, entry.size);
}

} // namespace mm6r::data
