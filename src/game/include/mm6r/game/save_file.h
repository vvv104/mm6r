#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_writer.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/people_save.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/party.h"
#include "mm6r/game/world.h"
#include "mm6r/rules/character.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

// The saves: files of the original (*.mm6, docs/en/03-data-formats.md), read
// and written, so that either game goes on from a save of the other (ADR-0015).
namespace mm6r::game {

// A save read.
struct SavedGame {
    std::shared_ptr<const data::LodArchive> files; // LodMapSource::setSaved takes its maps
    data::SaveHeader header;
    data::SavedParty party;
    std::vector<data::SavedPerson> people;
    std::filesystem::path file; // where it was read from

    // Where the party stands on header.map.
    [[nodiscard]] Placement placement() const noexcept;
};
[[nodiscard]] core::Result<SavedGame> openSave(const std::filesystem::path& file);

// The hash of the log of the actions among `files` (those of a save to be
// written, saveFiles), as World::logStored takes it: what tells that the
// save on disk is still that one when the next is written.
[[nodiscard]] std::uint64_t logHashOf(std::span<const data::LodFile> files);

// Puts into `world` all that `save` keeps but its maps' states (those come
// from the map source): the party, what it knows and has seen, the shops, the
// people and the time. Before the party enters a map: what runs as the map
// loads, its timers and its refill go by them.
[[nodiscard]] core::Result<void> bringSave(World& world, const SavedGame& save, const MapSource& maps,
                                           const rules::CharacterRules& rules);

// The game as it is in `world`, the files of a save but its picture: `name`
// the player gave it. What we do not read stays as the save the game went on
// from has it (the maps' source keeps it), or is as in a new game of the
// original.
[[nodiscard]] core::Result<std::vector<data::LodFile>>
saveFiles(World& world, const MapSource& maps, const rules::CharacterRules& rules, const std::string& name);
// Their bytes as a save with `picture`, the view the Load window shows
// (150x112 in the original's), which may come later than the rest.
[[nodiscard]] core::Result<std::vector<std::byte>> packSave(std::vector<data::LodFile> files,
                                                            const core::Image& picture);

// Puts `bytes` into `file` whole or not at all: written beside it first, then
// put in its place.
[[nodiscard]] core::Result<void> storeSave(const std::filesystem::path& file,
                                           std::span<const std::byte> bytes);

} // namespace mm6r::game
