#include "mm6r/game/map_source.h"

#include "mm6r/core/vfs.h"
#include "mm6r/data/lod_entry.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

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

LodMapSource::LodMapSource(data::LodArchive games, data::LodArchive icons, data::TileTable tiles,
                           data::DecorationList decorations, data::HouseTable houses, data::NumberedText text)
    : m_games(std::move(games)), m_icons(std::move(icons)), m_tiles(std::move(tiles)),
      m_decorations(std::move(decorations)), m_houses(std::move(houses)), m_text(std::move(text)) {}

namespace {

Result<std::vector<std::byte>> dataFile(const data::LodArchive& archive, std::string_view name) {
    const auto entry = archive.data(name);
    if (!entry) {
        return entry.error();
    }
    return data::unpackDataFile(entry.value(), std::string(name));
}

Result<data::TabTable> tableFile(const data::LodArchive& archive, std::string_view name) {
    const auto bytes = dataFile(archive, name);
    if (!bytes) {
        return bytes.error();
    }
    return data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        std::string(name));
}

} // namespace

Result<LodMapSource> LodMapSource::open(const std::filesystem::path& gameDir) {
    core::Vfs vfs;
    if (auto mounted = vfs.mountDirectory(gameDir); !mounted) {
        return mounted.error();
    }
    auto games = openArchive(vfs, "data/games.lod");
    if (!games) {
        return games.error();
    }
    auto icons = openArchive(vfs, "data/icons.lod");
    if (!icons) {
        return icons.error();
    }
    const auto tileBytes = dataFile(icons.value(), "dtile.bin");
    if (!tileBytes) {
        return tileBytes.error();
    }
    auto tiles = data::TileTable::parse(tileBytes.value());
    if (!tiles) {
        return tiles.error();
    }
    const auto decorationBytes = dataFile(icons.value(), "ddeclist.bin");
    if (!decorationBytes) {
        return decorationBytes.error();
    }
    auto decorations = data::DecorationList::parse(decorationBytes.value());
    if (!decorations) {
        return decorations.error();
    }
    const auto houses = tableFile(icons.value(), "2devents.txt");
    if (!houses) {
        return houses.error();
    }
    const auto text = tableFile(icons.value(), "global.txt");
    if (!text) {
        return text.error();
    }
    return LodMapSource(std::move(games).value(), std::move(icons).value(), std::move(tiles).value(),
                        std::move(decorations).value(), data::HouseTable::parse(houses.value()),
                        data::NumberedText::parse(text.value()));
}

Result<data::IndoorMapFiles> LodMapSource::indoor(std::string_view name) const {
    return data::loadIndoorMap(m_games, name);
}

Result<data::OutdoorMapFiles> LodMapSource::outdoor(std::string_view name) const {
    return data::loadOutdoorMap(m_games, name);
}

Result<MapScript> LodMapSource::script(std::string_view name) const {
    MapScript script;
    const std::string events = std::string(name) + ".evt";
    if (m_icons.find(events) != nullptr) {
        const auto bytes = dataFile(m_icons, events);
        if (!bytes) {
            return bytes.error();
        }
        auto parsed = data::EvtScript::parse(bytes.value(), events);
        if (!parsed) {
            return parsed.error();
        }
        script.events = std::move(parsed).value();
    }
    const std::string strings = std::string(name) + ".str";
    if (m_icons.find(strings) != nullptr) {
        const auto bytes = dataFile(m_icons, strings);
        if (!bytes) {
            return bytes.error();
        }
        script.strings = data::parseEvtStrings(bytes.value());
    }
    return script;
}

} // namespace mm6r::game
