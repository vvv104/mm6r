#pragma once

#include "mm6r/data/lod_archive.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

enum class LodEntryKind {
    Map,         // *.blv, *.odm in games.lod
    MapState,    // *.dlv, *.ddm in games.lod
    Image,       // icons.lod / bitmaps.lod entry with pixels and a palette
    Palette,     // pal* entry: empty header + 768-byte palette
    TextTable,   // *.txt
    BinaryTable, // *.bin
    Script,      // *.evt
    Strings,     // *.str
    Sprite,      // sprites.lod entry
    File,        // other file in icons.lod / bitmaps.lod
    Unknown,
};

[[nodiscard]] std::string_view kindName(LodEntryKind kind);

// What an archive entry is, from its directory, name and header.
struct LodEntryInfo {
    std::string archive; // archive file name, as given
    std::string name;
    LodEntryKind kind = LodEntryKind::Unknown;
    std::uint32_t storedSize = 0;
    std::uint32_t unpackedSize = 0; // size after decompression; 0 when not known yet
    std::uint16_t width = 0;        // images only
    std::uint16_t height = 0;       // images only
    std::string key;                // asset key (07-asset-pipeline.md), empty for non-visual entries
};

// Describes every entry of `archive`. `archiveName` is stored in the result.
// Classification (observed on the MM6 archives):
//   - directory "maps": .blv/.odm maps, .dlv/.ddm map states; unpacked size
//     from the 8-byte size header;
//   - directories "icons" and "bitmaps": the 48-byte header (lod_entry.h);
//     pixel size != 0 is an image (width at +24, height at +26), an empty
//     header with a 768-byte body is a palette, otherwise a file classified
//     by its extension;
//   - directory "chapter" (new.lod, the running game's state): packed map
//     states as in "maps", every other entry a raw file;
//   - directories starting with "sprites": sprites.
// Keys: tex/<name> for bitmaps images, ui/<name> for icons images,
// sprite/<name> for sprites; names in lower case.
[[nodiscard]] std::vector<LodEntryInfo> describeEntries(const LodArchive& archive,
                                                        std::string_view archiveName);

} // namespace mm6r::data
