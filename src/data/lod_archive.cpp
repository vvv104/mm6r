#include "mm6r/data/lod_archive.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <format>
#include <utility>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kHeaderSize = 0x100;
constexpr std::size_t kDirectoryCountOffset = 0xAC;
constexpr std::size_t kNameSize = 16;

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        };
        return lower(x) == lower(y);
    });
}

struct DirectoryRecord {
    std::string name;
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
    std::uint16_t entryCount = 0;
};

Result<DirectoryRecord> readDirectoryRecord(BinaryReader& reader) {
    DirectoryRecord record;
    auto name = reader.readFixedString(kNameSize);
    auto offset = reader.read<std::uint32_t>();
    auto size = reader.read<std::uint32_t>();
    auto unknown = reader.skip(4);
    auto count = reader.read<std::uint16_t>();
    auto unknownTail = reader.skip(2);
    if (!name || !offset || !size || !unknown || !count || !unknownTail) {
        return makeError("truncated directory record");
    }
    record.name = std::move(name).value();
    record.offset = offset.value();
    record.size = size.value();
    record.entryCount = count.value();
    return record;
}

} // namespace

Result<LodArchive> LodArchive::open(const std::filesystem::path& path) {
    auto file = core::MappedFile::open(path);
    if (!file) {
        return file.error();
    }
    LodArchive archive;
    archive.m_source = path.filename().generic_string();
    archive.m_file = std::move(file).value();
    if (auto parsed = archive.parse(archive.m_file->bytes()); !parsed) {
        return parsed.error();
    }
    return archive;
}

Result<LodArchive> LodArchive::fromBytes(std::vector<std::byte> bytes, std::string source) {
    LodArchive archive;
    archive.m_source = std::move(source);
    archive.m_memory = std::move(bytes);
    if (auto parsed = archive.parse(archive.m_memory); !parsed) {
        return parsed.error();
    }
    return archive;
}

Result<void> LodArchive::parse(std::span<const std::byte> bytes) {
    m_bytes = bytes;
    BinaryReader reader(bytes, m_source);
    if (bytes.size() < kHeaderSize) {
        return makeError("file too small for a LOD header", m_source);
    }
    const auto signature = reader.readFixedString(4);
    if (!signature || signature.value() != "LOD") {
        return makeError("not a LOD archive (bad signature)", m_source);
    }
    m_version = reader.readFixedString(80).value();
    m_description = reader.readFixedString(80).value();
    (void)reader.seek(kDirectoryCountOffset);
    const std::uint32_t directoryCount = reader.read<std::uint32_t>().value();

    if (auto moved = reader.seek(kHeaderSize); !moved) {
        return moved.error();
    }
    for (std::uint32_t d = 0; d < directoryCount; ++d) {
        auto directory = readDirectoryRecord(reader);
        if (!directory) {
            return makeError(directory.error().message, std::format("{} directory #{}", m_source, d));
        }
        const DirectoryRecord& dir = directory.value();
        auto dirReader = reader.subReader(dir.offset, dir.size);
        if (!dirReader) {
            return makeError("directory outside the file",
                             std::format("{} directory '{}'", m_source, dir.name));
        }
        BinaryReader& table = dirReader.value();
        for (std::uint16_t e = 0; e < dir.entryCount; ++e) {
            auto name = table.readFixedString(kNameSize);
            auto offset = table.read<std::uint32_t>();
            auto size = table.read<std::uint32_t>();
            auto unknown = table.skip(8);
            if (!name || !offset || !size || !unknown) {
                return makeError("entry table exceeds its directory",
                                 std::format("{} directory '{}' entry #{}", m_source, dir.name, e));
            }
            if (offset.value() > dir.size || size.value() > dir.size - offset.value()) {
                return makeError("entry outside its directory",
                                 std::format("{} entry '{}'", m_source, name.value()));
            }
            m_entries.push_back(LodEntry{.name = std::move(name).value(),
                                         .directory = dir.name,
                                         .offset = std::uint64_t{dir.offset} + offset.value(),
                                         .size = size.value()});
        }
    }
    return {};
}

void LodArchive::overlay(LodArchive patch) {
    for (LodEntry entry : patch.m_entries) {
        entry.patched = true;
        const auto same = std::ranges::find_if(
            m_entries, [&entry](const LodEntry& e) { return equalsIgnoreCase(e.name, entry.name); });
        if (same == m_entries.end()) {
            m_entries.push_back(std::move(entry));
        } else {
            *same = std::move(entry);
        }
    }
    m_patch = std::make_shared<const LodArchive>(std::move(patch));
}

const LodEntry* LodArchive::find(std::string_view name) const {
    const auto it =
        std::ranges::find_if(m_entries, [name](const LodEntry& e) { return equalsIgnoreCase(e.name, name); });
    return it == m_entries.end() ? nullptr : &*it;
}

std::span<const std::byte> LodArchive::data(const LodEntry& entry) const {
    const auto& bytes = entry.patched && m_patch ? m_patch->m_bytes : m_bytes;
    return bytes.subspan(static_cast<std::size_t>(entry.offset), entry.size);
}

Result<LodArchive> openGameArchive(const core::Vfs& vfs, std::string_view path) {
    const auto at = vfs.resolve(path);
    if (!at) {
        return at.error();
    }
    auto archive = LodArchive::open(at.value());
    if (!archive) {
        return archive.error();
    }
    const auto slash = path.rfind('/');
    const auto folder = slash == std::string_view::npos ? std::string_view{} : path.substr(0, slash + 1);
    const auto name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const std::string patchPath = std::format("{}00 patch.{}", folder, name);
    if (vfs.exists(patchPath)) {
        const auto patchAt = vfs.resolve(patchPath);
        if (!patchAt) {
            return patchAt.error();
        }
        auto patch = LodArchive::open(patchAt.value());
        if (!patch) {
            return patch.error();
        }
        archive.value().overlay(std::move(patch).value());
    }
    return archive;
}

Result<std::span<const std::byte>> LodArchive::data(std::string_view name) const {
    const LodEntry* entry = find(name);
    if (entry == nullptr) {
        return makeError(std::format("no entry '{}'", name), m_source);
    }
    return data(*entry);
}

} // namespace mm6r::data
