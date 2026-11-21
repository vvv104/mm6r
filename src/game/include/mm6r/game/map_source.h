#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/map_files.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/data/tile_table.h"

#include <filesystem>
#include <string_view>

namespace mm6r::game {

// Where the world reads maps from: the original's games.lod, or a fake in
// tests. `name` has no extension; any letter case.
class MapSource {
public:
    MapSource() = default;
    MapSource(const MapSource&) = default;
    MapSource(MapSource&&) = default;
    MapSource& operator=(const MapSource&) = default;
    MapSource& operator=(MapSource&&) = default;
    virtual ~MapSource() = default;

    [[nodiscard]] virtual core::Result<data::IndoorMapFiles> indoor(std::string_view name) const = 0;
    [[nodiscard]] virtual core::Result<data::OutdoorMapFiles> outdoor(std::string_view name) const = 0;

    // The terrain tiles (dtile.bin), for what the ground of an outdoor map is.
    [[nodiscard]] virtual const data::TileTable& tiles() const noexcept = 0;

    // The decoration kinds (ddeclist.bin), for which decorations block.
    [[nodiscard]] virtual const data::DecorationList& decorations() const noexcept = 0;
};

// The maps of <gameDir>/data/games.lod, and dtile.bin and ddeclist.bin of
// icons.lod (any letter case).
class LodMapSource final : public MapSource {
public:
    static core::Result<LodMapSource> open(const std::filesystem::path& gameDir);

    [[nodiscard]] core::Result<data::IndoorMapFiles> indoor(std::string_view name) const override;
    [[nodiscard]] core::Result<data::OutdoorMapFiles> outdoor(std::string_view name) const override;
    [[nodiscard]] const data::TileTable& tiles() const noexcept override { return m_tiles; }
    [[nodiscard]] const data::DecorationList& decorations() const noexcept override { return m_decorations; }

private:
    LodMapSource(data::LodArchive games, data::TileTable tiles, data::DecorationList decorations);

    data::LodArchive m_games;
    data::TileTable m_tiles;
    data::DecorationList m_decorations;
};

} // namespace mm6r::game
