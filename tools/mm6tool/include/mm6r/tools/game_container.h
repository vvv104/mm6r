#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/snd_archive.h"
#include "mm6r/data/vid_archive.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mm6r::tools {

// What pictures (images and sprites) of an archive are unpacked into.
enum class PictureForm : std::uint8_t {
    Bmp, // 8 bits a pixel with the original's own palette; its size is known beforehand
    Png, // RGBA, what the game leaves out transparent
};

// A file of an archive as it is unpacked.
struct ContainerFile {
    std::string name;             // ASCII, fit for a file name, unique in the archive whatever its case
    std::uint64_t storedSize = 0; // in the archive
    std::uint64_t size = 0;       // unpacked; 0 for a PNG, not known before it is made
};

// Any archive of the original game - *.lod, a save (*.mm6), *.snd, *.vid - as
// a list of files other programs open:
//   - pictures and sprites: <name>.bmp or <name>.png;
//   - palettes: <name>.act (256 x RGB, the colour table of picture editors);
//   - sounds: <name>.wav; videos: <name>.smk;
//   - tables, scripts, maps and their states: their own names, decompressed;
//   - the rest, and sprites with no bitmaps.lod beside their archive to take
//     the palettes from: as stored.
// A save has two header.bin; a name met again gets a number: "header (2).bin".
class GameContainer {
public:
    // A LOD by its first bytes, SND and VID (they have no mark) by extension.
    static core::Result<GameContainer> open(const std::filesystem::path& path, PictureForm pictures);

    [[nodiscard]] std::span<const ContainerFile> files() const noexcept { return m_files; }
    // The unpacked bytes of files()[index].
    [[nodiscard]] core::Result<std::vector<std::byte>> read(std::size_t index) const;

private:
    using Archive = std::variant<data::LodArchive, data::SndArchive, data::VidArchive>;
    enum class Content : std::uint8_t { Stored, Packed, Map, Image, Sprite, Palette };

    GameContainer(Archive archive, PictureForm pictures)
        : m_archive(std::move(archive)), m_pictures(pictures) {}

    void listLod(const data::LodArchive& lod);
    void add(const std::string& name, std::uint64_t storedSize, std::uint64_t size);
    [[nodiscard]] core::Result<std::vector<std::byte>> readLod(const data::LodArchive& lod,
                                                               std::size_t index) const;

    Archive m_archive;
    std::optional<data::LodArchive> m_bitmaps; // the palettes of sprites
    PictureForm m_pictures;
    std::vector<ContainerFile> m_files; // in the order of the archive's entries
    std::vector<Content> m_contents;    // of a LOD's entries
};

// bitmaps.lod next to `archive` (any letter case): it holds the sprite palettes.
core::Result<data::LodArchive> openSiblingBitmaps(const std::filesystem::path& archive);

// Palette pal<id> of `bitmaps`.
core::Result<data::Palette> spritePalette(const data::LodArchive& bitmaps, std::uint16_t id);

} // namespace mm6r::tools
