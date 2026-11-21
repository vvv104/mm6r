#include "mm6r/game/map_source.h"

#include "mm6r/core/vfs.h"
#include "mm6r/data/lod_entry.h"

#include <utility>

namespace mm6r::game {

using core::Result;

namespace {

Result<data::LodArchive> openArchive(const core::Vfs& vfs, std::string_view name) {
    const auto path = vfs.resolve(name);
    if (!path) {
        return path.error();
    }
    return data::LodArchive::open(path.value());
}

} // namespace

LodMapSource::LodMapSource(data::LodArchive games, data::TileTable tiles)
    : m_games(std::move(games)), m_tiles(std::move(tiles)) {}

Result<LodMapSource> LodMapSource::open(const std::filesystem::path& gameDir) {
    core::Vfs vfs;
    if (auto mounted = vfs.mountDirectory(gameDir); !mounted) {
        return mounted.error();
    }
    auto games = openArchive(vfs, "data/games.lod");
    if (!games) {
        return games.error();
    }
    const auto icons = openArchive(vfs, "data/icons.lod");
    if (!icons) {
        return icons.error();
    }
    const auto entry = icons.value().data("dtile.bin");
    if (!entry) {
        return entry.error();
    }
    const auto bytes = data::unpackDataFile(entry.value(), "dtile.bin");
    if (!bytes) {
        return bytes.error();
    }
    auto tiles = data::TileTable::parse(bytes.value());
    if (!tiles) {
        return tiles.error();
    }
    return LodMapSource(std::move(games).value(), std::move(tiles).value());
}

Result<data::IndoorMapFiles> LodMapSource::indoor(std::string_view name) const {
    return data::loadIndoorMap(m_games, name);
}

Result<data::OutdoorMapFiles> LodMapSource::outdoor(std::string_view name) const {
    return data::loadOutdoorMap(m_games, name);
}

} // namespace mm6r::game
