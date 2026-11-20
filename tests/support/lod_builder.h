#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/zlib_util.h"

namespace mm6r::test {

// Builds a synthetic LOD archive in the layout documented in
// mm6r/data/lod_archive.h. Only test data generated here goes into fixtures.
class LodBuilder {
public:
    LodBuilder(std::string version, std::string description)
        : m_version(std::move(version)), m_description(std::move(description)) {}

    LodBuilder& directory(std::string name) {
        m_directories.push_back({std::move(name), {}});
        return *this;
    }

    // Adds an entry to the last directory.
    LodBuilder& entry(std::string name, std::vector<std::byte> data) {
        m_directories.back().entries.push_back({std::move(name), std::move(data)});
        return *this;
    }

    LodBuilder& entry(std::string name, std::string_view text) {
        std::vector<std::byte> data;
        for (const char c : text) {
            data.push_back(static_cast<std::byte>(c));
        }
        return entry(std::move(name), std::move(data));
    }

    [[nodiscard]] std::vector<std::byte> build() const {
        std::vector<std::byte> out(0x100 + 32 * m_directories.size());
        writeText(out, 0x000, "LOD", 4);
        writeText(out, 0x004, m_version, 80);
        writeText(out, 0x054, m_description, 80);
        write32(out, 0x0A4, 100);
        write32(out, 0x0AC, static_cast<std::uint32_t>(m_directories.size()));

        for (std::size_t d = 0; d < m_directories.size(); ++d) {
            const Directory& dir = m_directories[d];
            const std::size_t dirStart = out.size();
            const std::size_t tableSize = 32 * dir.entries.size();
            out.resize(dirStart + tableSize);
            for (std::size_t e = 0; e < dir.entries.size(); ++e) {
                const Entry& entry = dir.entries[e];
                const std::size_t record = dirStart + 32 * e;
                writeText(out, record, entry.name, 16);
                write32(out, record + 16, static_cast<std::uint32_t>(out.size() - dirStart));
                write32(out, record + 20, static_cast<std::uint32_t>(entry.data.size()));
                out.insert(out.end(), entry.data.begin(), entry.data.end());
            }
            const std::size_t header = 0x100 + 32 * d;
            writeText(out, header, dir.name, 16);
            write32(out, header + 16, static_cast<std::uint32_t>(dirStart));
            write32(out, header + 20, static_cast<std::uint32_t>(out.size() - dirStart));
            write16(out, header + 28, static_cast<std::uint16_t>(dir.entries.size()));
        }
        return out;
    }

    // Entry with the 48-byte icons/bitmaps header (see mm6r/data/lod_entry.h)
    // followed by `bodySize` zero bytes.
    static std::vector<std::byte> headerEntry(std::string_view name, std::uint32_t pixelSize,
                                              std::uint32_t dataSize, std::uint16_t width,
                                              std::uint16_t height, std::uint32_t unpackedSize,
                                              std::size_t bodySize) {
        std::vector<std::byte> out(48 + bodySize);
        writeText(out, 0, name, 16);
        write32(out, 16, pixelSize);
        write32(out, 20, dataSize);
        write16(out, 24, width);
        write16(out, 26, height);
        write32(out, 40, unpackedSize);
        return out;
    }

    static std::vector<std::byte> fileEntry(std::string_view name, std::uint32_t dataSize,
                                            std::uint32_t unpackedSize) {
        return headerEntry(name, 0, dataSize, 0, 0, unpackedSize, dataSize);
    }

    // Image: pixels (data) followed by a 768-byte palette.
    static std::vector<std::byte> imageEntry(std::string_view name, std::uint16_t width, std::uint16_t height,
                                             std::uint32_t dataSize) {
        return headerEntry(name, std::uint32_t{width} * height, dataSize, width, height,
                           std::uint32_t{width} * height, dataSize + 768);
    }

    static std::vector<std::byte> paletteEntry(std::string_view name) {
        return headerEntry(name, 0, 0, 0, 0, 0, 768);
    }

    // games.lod entry: u32 packed size, u32 unpacked size, then the stream.
    static std::vector<std::byte> mapEntry(std::uint32_t packedSize, std::uint32_t unpackedSize) {
        std::vector<std::byte> out(8 + packedSize);
        write32(out, 0, packedSize);
        write32(out, 4, unpackedSize);
        return out;
    }

    struct SpriteSpan {
        std::int16_t begin; // -1: empty row
        std::int16_t end;
    };

    // sprites.lod entry with one span per row; span pixel values are
    // 10 * row + column. `packed` zlib-compresses the pixels.
    static std::vector<std::byte> spriteEntry(std::string_view name, std::uint16_t width,
                                              const std::vector<SpriteSpan>& rows, std::uint16_t paletteId,
                                              bool packed = false) {
        std::vector<std::byte> pixels;
        std::vector<std::byte> table(8 * rows.size());
        for (std::size_t y = 0; y < rows.size(); ++y) {
            const SpriteSpan span = rows[y];
            write16(table, 8 * y, static_cast<std::uint16_t>(span.begin));
            write16(table, (8 * y) + 2, static_cast<std::uint16_t>(span.end));
            write32(table, (8 * y) + 4, static_cast<std::uint32_t>(pixels.size()));
            for (int x = span.begin; span.begin >= 0 && x <= span.end; ++x) {
                pixels.push_back(static_cast<std::byte>((10 * static_cast<int>(y)) + x));
            }
        }
        const std::vector<std::byte> data = packed ? deflate(pixels) : pixels;
        std::vector<std::byte> entry(32);
        writeText(entry, 0, name, 12);
        write32(entry, 12, static_cast<std::uint32_t>(data.size()));
        write16(entry, 16, width);
        write16(entry, 18, static_cast<std::uint16_t>(rows.size()));
        write16(entry, 20, paletteId);
        write16(entry, 24, 5);      // unknown18
        write16(entry, 26, 0xFFFF); // unknown1A
        write32(entry, 28, packed ? static_cast<std::uint32_t>(pixels.size()) : 0);
        entry.insert(entry.end(), table.begin(), table.end());
        entry.insert(entry.end(), data.begin(), data.end());
        return entry;
    }

    static void write16(std::vector<std::byte>& out, std::size_t at, std::uint16_t value) {
        out[at] = static_cast<std::byte>(value & 0xFFu);
        out[at + 1] = static_cast<std::byte>(value >> 8u);
    }

    static void write32(std::vector<std::byte>& out, std::size_t at, std::uint32_t value) {
        for (std::size_t i = 0; i < 4; ++i) {
            out[at + i] = static_cast<std::byte>((value >> (8 * i)) & 0xFFu);
        }
    }

private:
    struct Entry {
        std::string name;
        std::vector<std::byte> data;
    };
    struct Directory {
        std::string name;
        std::vector<Entry> entries;
    };

    static void writeText(std::vector<std::byte>& out, std::size_t at, std::string_view text,
                          std::size_t field) {
        for (std::size_t i = 0; i < text.size() && i < field; ++i) {
            out[at + i] = static_cast<std::byte>(text[i]);
        }
    }

    std::string m_version;
    std::string m_description;
    std::vector<Directory> m_directories;
};

} // namespace mm6r::test
