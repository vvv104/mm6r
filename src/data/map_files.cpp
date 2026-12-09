#include "mm6r/data/map_files.h"

#include "mm6r/data/lod_entry.h"

#include <cstddef>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace mm6r::data {

using core::Result;

namespace {

Result<std::vector<std::byte>> mapFile(const LodArchive& games, const std::string& name) {
    const auto entry = games.data(name);
    if (!entry) {
        return entry.error();
    }
    return unpackMapEntry(entry.value(), name);
}

// A map's state: the save's, if it has it, else the game's.
Result<std::vector<std::byte>> stateFile(const LodArchive& games, const LodArchive* saved,
                                         const std::string& name) {
    return mapFile(saved != nullptr && saved->find(name) != nullptr ? *saved : games, name);
}

} // namespace

Result<IndoorMapFiles> loadIndoorMap(const LodArchive& games, std::string_view name,
                                     const LodArchive* saved) {
    const std::string blvName = std::format("{}.blv", name);
    const std::string dlvName = std::format("{}.dlv", name);
    const auto blvBytes = mapFile(games, blvName);
    if (!blvBytes) {
        return blvBytes.error();
    }
    auto geometry = parseBlv(blvBytes.value(), blvName);
    if (!geometry) {
        return geometry.error();
    }
    const auto dlvBytes = stateFile(games, saved, dlvName);
    if (!dlvBytes) {
        return dlvBytes.error();
    }
    auto state = parseDlv(dlvBytes.value(), geometry.value(), dlvName);
    if (!state) {
        return state.error();
    }
    return IndoorMapFiles{.geometry = std::move(geometry).value(), .state = std::move(state).value()};
}

Result<OutdoorMapFiles> loadOutdoorMap(const LodArchive& games, std::string_view name,
                                       const LodArchive* saved) {
    const std::string odmName = std::format("{}.odm", name);
    const std::string ddmName = std::format("{}.ddm", name);
    const auto odmBytes = mapFile(games, odmName);
    if (!odmBytes) {
        return odmBytes.error();
    }
    auto geometry = parseOdm(odmBytes.value(), odmName);
    if (!geometry) {
        return geometry.error();
    }
    const auto ddmBytes = stateFile(games, saved, ddmName);
    if (!ddmBytes) {
        return ddmBytes.error();
    }
    auto state = parseDdm(ddmBytes.value(), ddmName);
    if (!state) {
        return state.error();
    }
    return OutdoorMapFiles{.geometry = std::move(geometry).value(), .state = std::move(state).value()};
}

} // namespace mm6r::data
