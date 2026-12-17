#include "mm6r/tools/game_container.h"

#include "mm6r/core/png.h"
#include "mm6r/data/binary_reader.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/lod_inventory.h"
#include "mm6r/data/lod_sprite.h"

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <set>
#include <string_view>
#include <system_error>

namespace mm6r::tools {

namespace {

constexpr std::size_t kColours = 256;
constexpr std::size_t kEntryHeaderSize = 48; // lod_entry.h
constexpr std::size_t kPaletteFileSize = kColours * 3;
constexpr std::size_t kSpriteSizeOffset = 16; // lod_sprite.h: u16 width, u16 height

// A BMP file: 14 bytes of file header, 40 of picture header, the colours,
// then the rows from the lowest up, each filled up to 4 bytes.
constexpr std::size_t kBmpFileHeader = 14;
constexpr std::size_t kBmpPictureHeader = 40;
constexpr std::size_t kBmpPixels = kBmpFileHeader + kBmpPictureHeader + (kColours * 4);

std::string lowerAscii(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return out;
}

// `name` with what no file name may hold (or is not ASCII) made '_'.
std::string fileName(std::string_view name) {
    std::string out(name);
    for (char& c : out) {
        if (c < ' ' || c > '~' || std::string_view("/\\:*?\"<>|").find(c) != std::string_view::npos) {
            c = '_';
        }
    }
    // Windows drops spaces and dots at the end; "." and ".." are directories.
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) {
        out.pop_back();
    }
    return out.empty() ? "_" : out;
}

std::string withExtension(const std::string& name, std::string_view extension) {
    return lowerAscii(name).ends_with(extension) ? name : name + std::string(extension);
}

std::size_t bmpStride(std::size_t width) {
    return (width + 3) / 4 * 4;
}

std::size_t bmpSize(std::size_t width, std::size_t height) {
    return kBmpPixels + (bmpStride(width) * height);
}

std::vector<std::byte> encodeBmp(std::span<const std::uint8_t> indices, std::size_t width, std::size_t height,
                                 const data::Palette& palette) {
    std::vector<std::byte> out;
    const std::size_t size = bmpSize(width, height);
    out.reserve(size);
    const auto put = [&out](std::size_t value, unsigned bytes) {
        for (unsigned i = 0; i < bytes; ++i) {
            out.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xFFU));
        }
    };
    out.push_back(std::byte{'B'});
    out.push_back(std::byte{'M'});
    put(size, 4);
    put(0, 4);
    put(kBmpPixels, 4);
    put(kBmpPictureHeader, 4);
    put(width, 4);
    put(height, 4);
    put(1, 2); // planes
    put(8, 2); // bits a pixel
    put(0, 4); // not compressed
    put(size - kBmpPixels, 4);
    put(0, 8); // pixels a metre: not said
    put(kColours, 4);
    put(0, 4); // every colour counts
    for (const auto& colour : palette) {
        put(colour.b, 1);
        put(colour.g, 1);
        put(colour.r, 1);
        put(0, 1);
    }
    for (std::size_t row = height; row-- > 0;) {
        const auto bytes = std::as_bytes(indices.subspan(row * width, width));
        out.insert(out.end(), bytes.begin(), bytes.end());
        out.resize(out.size() + bmpStride(width) - width);
    }
    return out;
}

std::vector<std::byte> copyOf(std::span<const std::byte> bytes) {
    return {bytes.begin(), bytes.end()};
}

bool isLod(const std::filesystem::path& path) {
    std::array<char, 4> mark{};
    std::ifstream file(path, std::ios::binary);
    file.read(mark.data(), static_cast<std::streamsize>(mark.size()));
    return file && std::string_view(mark.data(), mark.size()) == std::string_view("LOD\0", 4);
}

} // namespace

core::Result<data::LodArchive> openSiblingBitmaps(const std::filesystem::path& archive) {
    std::error_code error;
    const auto directory = std::filesystem::absolute(archive, error).parent_path();
    for (const auto& file : std::filesystem::directory_iterator(directory, error)) {
        // Compared as wide text: not every name of the player's files has one
        // of narrow characters.
        std::u8string name = file.path().filename().u8string();
        for (char8_t& c : name) {
            c = static_cast<char8_t>(c >= u8'A' && c <= u8'Z' ? c - u8'A' + u8'a' : c);
        }
        if (name == u8"bitmaps.lod") {
            return data::LodArchive::open(file.path());
        }
    }
    return core::makeError("sprite palettes need bitmaps.lod next to the archive", archive.string());
}

core::Result<data::Palette> spritePalette(const data::LodArchive& bitmaps, std::uint16_t id) {
    const std::string name = std::format("pal{:03}", id);
    const auto entry = bitmaps.data(name);
    if (!entry) {
        return entry.error();
    }
    return data::decodeLodPalette(entry.value(), name);
}

core::Result<GameContainer> GameContainer::open(const std::filesystem::path& path, PictureForm pictures) {
    if (isLod(path)) {
        auto lod = data::LodArchive::open(path);
        if (!lod) {
            return lod.error();
        }
        GameContainer container(std::move(lod).value(), pictures);
        const auto& archive = std::get<data::LodArchive>(container.m_archive);
        const bool sprites = std::ranges::any_of(archive.entries(), [](const data::LodEntry& entry) {
            return lowerAscii(entry.directory).starts_with("sprites");
        });
        if (sprites) {
            if (auto bitmaps = openSiblingBitmaps(path)) {
                container.m_bitmaps = std::move(bitmaps).value();
            }
        }
        container.listLod(archive);
        return container;
    }
    const auto extension = path.extension();
    if (extension == ".snd" || extension == ".SND") {
        auto snd = data::SndArchive::open(path);
        if (!snd) {
            return snd.error();
        }
        GameContainer container(std::move(snd).value(), pictures);
        for (const auto& entry : std::get<data::SndArchive>(container.m_archive).entries()) {
            container.add(withExtension(entry.name, ".wav"), entry.size, entry.unpackedSize);
        }
        return container;
    }
    if (extension == ".vid" || extension == ".VID") {
        auto vid = data::VidArchive::open(path);
        if (!vid) {
            return vid.error();
        }
        GameContainer container(std::move(vid).value(), pictures);
        for (const auto& entry : std::get<data::VidArchive>(container.m_archive).entries()) {
            container.add(withExtension(entry.name, ".smk"), entry.size, entry.size);
        }
        return container;
    }
    return core::makeError("not an archive of the original game", path.string());
}

void GameContainer::add(const std::string& name, std::uint64_t storedSize, std::uint64_t size) {
    m_files.push_back({.name = fileName(name), .storedSize = storedSize, .size = size});
}

void GameContainer::listLod(const data::LodArchive& lod) {
    const auto entries = lod.entries();
    const auto infos = data::describeEntries(lod, {});
    const std::string_view picture = m_pictures == PictureForm::Png ? ".png" : ".bmp";
    const auto pictureSize = [this](std::size_t width, std::size_t height) {
        return m_pictures == PictureForm::Png ? 0 : bmpSize(width, height);
    };
    std::set<std::string> taken;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const auto& info = infos[i];
        auto content = Content::Stored;
        std::string name = entry.name;
        std::uint64_t size = entry.size;
        switch (info.kind) {
        case data::LodEntryKind::Map:
        case data::LodEntryKind::MapState:
            content = Content::Map;
            size = info.unpackedSize;
            break;
        case data::LodEntryKind::Image:
            content = Content::Image;
            name += picture;
            size = pictureSize(info.width, info.height);
            break;
        case data::LodEntryKind::Palette:
            content = Content::Palette;
            name += ".act";
            size = kPaletteFileSize;
            break;
        case data::LodEntryKind::Sprite: {
            data::BinaryReader reader(lod.data(entry));
            if (m_bitmaps && reader.seek(kSpriteSizeOffset) && reader.remaining() >= 4) {
                const auto width = reader.read<std::uint16_t>().value();
                const auto height = reader.read<std::uint16_t>().value();
                content = Content::Sprite;
                name += picture;
                size = pictureSize(width, height);
            }
            break;
        }
        case data::LodEntryKind::TextTable:
        case data::LodEntryKind::BinaryTable:
        case data::LodEntryKind::Script:
        case data::LodEntryKind::Strings:
            content = Content::Packed;
            size = info.unpackedSize;
            break;
        case data::LodEntryKind::File:
            // Those of a save have no header.
            if (lowerAscii(entry.directory) != "chapter") {
                content = Content::Packed;
                size = info.unpackedSize;
            }
            break;
        case data::LodEntryKind::Unknown:
            break;
        }
        name = fileName(name);
        const auto dot = std::min(name.rfind('.'), name.size());
        const std::string stem = name.substr(0, dot);
        const std::string extension = name.substr(dot);
        for (int copy = 2; !taken.insert(lowerAscii(name)).second; ++copy) {
            name = std::format("{} ({}){}", stem, copy, extension);
        }
        m_contents.push_back(content);
        add(name, entry.size, size);
    }
}

core::Result<std::vector<std::byte>> GameContainer::read(std::size_t index) const {
    if (index >= m_files.size()) {
        return core::makeError("no such file in the archive", std::to_string(index));
    }
    if (const auto* lod = std::get_if<data::LodArchive>(&m_archive)) {
        return readLod(*lod, index);
    }
    if (const auto* snd = std::get_if<data::SndArchive>(&m_archive)) {
        return snd->wave(snd->entries()[index]);
    }
    const auto& vid = std::get<data::VidArchive>(m_archive);
    return copyOf(vid.data(vid.entries()[index]));
}

core::Result<std::vector<std::byte>> GameContainer::readLod(const data::LodArchive& lod,
                                                            std::size_t index) const {
    const auto& entry = lod.entries()[index];
    const auto bytes = lod.data(entry);
    switch (m_contents[index]) {
    case Content::Stored:
        return copyOf(bytes);
    case Content::Packed:
        return data::unpackDataFile(bytes, entry.name);
    case Content::Map:
        return data::unpackMapEntry(bytes, entry.name);
    case Content::Palette:
        return copyOf(bytes.subspan(kEntryHeaderSize, kPaletteFileSize));
    case Content::Image: {
        const auto image = data::decodeLodImage(bytes, entry.name);
        if (!image) {
            return image.error();
        }
        const auto& picture = image.value();
        return m_pictures == PictureForm::Png
                   ? core::encodePng(data::toImage(picture))
                   : encodeBmp(picture.levels.front(), picture.width, picture.height, picture.palette);
    }
    case Content::Sprite: {
        const auto sprite = data::decodeLodSprite(bytes, entry.name);
        if (!sprite) {
            return sprite.error();
        }
        const auto& picture = sprite.value();
        if (!m_bitmaps) {
            return core::makeError("a sprite's palette is in bitmaps.lod, not found beside it", entry.name);
        }
        const auto palette = spritePalette(*m_bitmaps, picture.paletteId);
        if (!palette) {
            return palette.error();
        }
        return m_pictures == PictureForm::Png
                   ? core::encodePng(data::toImage(picture, palette.value()))
                   : encodeBmp(picture.indices, picture.width, picture.height, palette.value());
    }
    }
    return core::makeError("unknown content", entry.name);
}

} // namespace mm6r::tools
