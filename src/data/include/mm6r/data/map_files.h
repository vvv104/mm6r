#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/odm.h"

#include <string_view>

namespace mm6r::data {

// An indoor map of games.lod: <name>.blv, its geometry, and <name>.dlv, its
// initial state.
struct IndoorMapFiles {
    BlvMap geometry;
    DlvMap state;
};

// An outdoor map of games.lod: <name>.odm and <name>.ddm.
struct OutdoorMapFiles {
    OdmMap geometry;
    DdmMap state;
};

// Reads and parses the two files of the map `name` (no extension, any letter
// case) from `games`; its state (*.dlv, *.ddm) from `saved` instead when that
// holds it (a save of the original: the maps as the party left them).
[[nodiscard]] core::Result<IndoorMapFiles> loadIndoorMap(const LodArchive& games, std::string_view name,
                                                         const LodArchive* saved = nullptr);
[[nodiscard]] core::Result<OutdoorMapFiles> loadOutdoorMap(const LodArchive& games, std::string_view name,
                                                           const LodArchive* saved = nullptr);

} // namespace mm6r::data
