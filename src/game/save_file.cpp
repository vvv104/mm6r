#include "mm6r/game/save_file.h"

#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/pcx.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

namespace mm6r::game {

using core::makeError;
using core::Result;

namespace {

constexpr float kSavedTurn = 2048.0f; // the units of a turn in a save
constexpr const char* kHeaderFile = "header.bin";
constexpr const char* kPartyFile = "party.bin";
constexpr const char* kPeopleFile = "npcdata.bin";
constexpr const char* kPictureFile = "image.pcx";
constexpr const char* kOwnFile = "mm6r.json";
constexpr const char* kLogFile = "mm6r-log.jsonl"; // the log of the actions (action_log.h)

std::string lowerCase(std::string text) {
    std::ranges::transform(text, text.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    return text;
}

// The log in the save at `file` (empty if it has none); nullopt if the
// save cannot be read.
std::optional<std::string> logOfSave(const std::filesystem::path& file) {
    const auto archive = data::LodArchive::open(file);
    if (!archive) {
        return std::nullopt;
    }
    const auto log = archive.value().data(kLogFile);
    if (!log) {
        return std::string();
    }
    std::string text(log.value().size(), '\0');
    std::ranges::transform(log.value(), text.begin(), [](std::byte b) { return std::to_integer<char>(b); });
    return text;
}

std::string beaconFile(std::size_t character, std::size_t slot) {
    return std::format("lloyd{}{}.pcx", character + 1, slot + 1);
}

// What the party has seen of the map whose state `state` is, by its header.
void bringSeen(World& world, const std::string& name, std::span<const std::byte> state) {
    const auto header = [state]<std::size_t N>(std::array<std::byte, N>& out) {
        if (state.size() < N) {
            return false;
        }
        std::ranges::copy(state.first(N), out.begin());
        return true;
    };
    const auto stem = name.substr(0, name.size() - 4);
    if (name.ends_with(".dlv")) {
        if (decltype(data::DlvMap::header) bytes{}; header(bytes)) {
            world.setSeenOutlines(stem + ".blv", data::dlvSeenOutlines(bytes));
        }
    } else if (decltype(data::DdmMap::header) bytes{}; header(bytes)) {
        const auto seen = data::ddmExploration(bytes);
        world.setExplored(stem + ".odm", ExploredMap::fromGrids(static_cast<int>(data::kDdmExplorationCells),
                                                                seen.full, seen.partial));
    }
}

// What the original has no place for, in a file of our own beside its own
// (ADR-0015): it does not look at it and keeps it as it saves the game on.
constexpr std::string_view kVisitedKey = "visitedHouses";       // by number alone, of older saves
constexpr std::string_view kVisitedPlacesKey = "visitedPlaces"; // [map, number] each
constexpr std::string_view kAttackSpellsKey = "attackSpells";   // by character
constexpr std::string_view kWeatherSeedKey = "weatherSeed";

// None when there is nothing to keep.
std::optional<std::vector<std::byte>> writeOwn(const World& world) {
    std::vector<int> spells;
    for (const auto& character : world.roster().characters) {
        spells.push_back(character.attackSpell);
    }
    if (world.visitedHouses().empty() && world.visitedPlaces().empty() &&
        std::ranges::all_of(spells, [](int spell) { return spell == 0; }) && world.weatherSeed() == 0) {
        return std::nullopt;
    }
    nlohmann::json own;
    own[kVisitedKey] = world.visitedHouses();
    own[kVisitedPlacesKey] = nlohmann::json::array();
    for (const auto& [map, number] : world.visitedPlaces()) {
        own[kVisitedPlacesKey].push_back(nlohmann::json::array({map, number}));
    }
    own[kAttackSpellsKey] = spells;
    own[kWeatherSeedKey] = world.weatherSeed();
    const auto text = own.dump();
    const auto bytes = std::as_bytes(std::span(text));
    return std::vector<std::byte>(bytes.begin(), bytes.end());
}

// What of `bytes` is not as writeOwn writes it is left out: the game goes on
// without it.
void readOwn(std::span<const std::byte> bytes, World& world) {
    std::string text(bytes.size(), '\0');
    std::ranges::transform(bytes, text.begin(), [](std::byte b) { return std::to_integer<char>(b); });
    const auto own = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (!own.is_object()) {
        return;
    }
    const auto numbers = [&own](std::string_view key) {
        std::vector<std::uint32_t> out;
        if (const auto list = own.find(key); list != own.end() && list->is_array()) {
            for (const auto& number : *list) {
                out.push_back(number.is_number_unsigned() ? number.get<std::uint32_t>() : 0);
            }
        }
        return out;
    };
    if (const auto seed = own.find(kWeatherSeedKey); seed != own.end() && seed->is_number_unsigned()) {
        world.setWeatherSeed(seed->get<std::uint64_t>());
    }
    const auto houses = numbers(kVisitedKey);
    world.setVisitedHouses({houses.begin(), houses.end()});
    std::set<World::VisitedPlace> places;
    if (const auto list = own.find(kVisitedPlacesKey); list != own.end() && list->is_array()) {
        for (const auto& place : *list) {
            if (place.is_array() && place.size() == 2 && place[0].is_string() &&
                place[1].is_number_unsigned()) {
                places.emplace(place[0].get<std::string>(), place[1].get<std::uint32_t>());
            }
        }
    }
    world.setVisitedPlaces(std::move(places));
    const auto spells = numbers(kAttackSpellsKey);
    auto& characters = world.roster().characters;
    for (std::size_t i = 0; i < std::min(spells.size(), characters.size()); ++i) {
        // Only one the character knows.
        const auto& known = characters.at(i).spells;
        if (spells[i] > 0 && spells[i] <= known.size() && known[spells[i] - 1] != 0) {
            characters.at(i).attackSpell = static_cast<int>(spells[i]);
        }
    }
}

} // namespace

Placement SavedGame::placement() const noexcept {
    const auto& at = party.position;
    return {.position = {static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2])},
            .yaw = static_cast<float>(party.yaw) * 2.0f * std::numbers::pi_v<float> / kSavedTurn};
}

std::uint64_t logHashOf(std::span<const data::LodFile> files) {
    const auto log =
        std::ranges::find_if(files, [](const data::LodFile& f) { return lowerCase(f.name) == kLogFile; });
    std::string text;
    if (log != files.end()) {
        text.resize(log->bytes.size());
        std::ranges::transform(log->bytes, text.begin(),
                               [](std::byte b) { return std::to_integer<char>(b); });
    }
    return logHash(text);
}

Result<SavedGame> openSave(const std::filesystem::path& file) {
    const auto source = file.generic_string();
    auto opened = data::LodArchive::open(file);
    if (!opened) {
        return opened.error();
    }
    SavedGame save;
    save.file = file;
    save.files = std::make_shared<const data::LodArchive>(std::move(opened).value());
    const auto headerBytes = save.files->data(kHeaderFile);
    if (!headerBytes) {
        return headerBytes.error();
    }
    auto header = data::parseSaveHeader(headerBytes.value(), source);
    if (!header) {
        return header.error();
    }
    save.header = std::move(header).value();
    const auto partyBytes = save.files->data(kPartyFile);
    if (!partyBytes) {
        return partyBytes.error();
    }
    auto party = data::parsePartySave(partyBytes.value(), source);
    if (!party) {
        return party.error();
    }
    save.party = std::move(party).value();
    const auto peopleBytes = save.files->data(kPeopleFile);
    if (!peopleBytes) {
        return peopleBytes.error();
    }
    auto people = data::parsePeopleSave(peopleBytes.value(), source);
    if (!people) {
        return people.error();
    }
    save.people = std::move(people).value();
    return save;
}

Result<void> bringSave(World& world, const SavedGame& save, const MapSource& maps,
                       const rules::CharacterRules& rules) {
    auto party = importParty(save.party, rules);
    if (!party) {
        return party.error();
    }
    importBeacons(party.value(), save.party, maps.mapFiles(),
                  [&save](std::size_t character, std::size_t slot) {
                      const auto name = beaconFile(character, slot);
                      const auto bytes = save.files->data(name);
                      if (!bytes) {
                          return core::Image{};
                      }
                      auto picture = data::decodePcx(bytes.value(), name);
                      return picture ? std::move(picture).value() : core::Image{};
                  });
    world.roster() = std::move(party).value();
    world.importGoods(save.party);
    world.importPeople(save.people);
    world.setQuestBits({save.party.questBits.begin(), save.party.questBits.end()});
    world.setAutonotes({save.party.autonotes.begin(), save.party.autonotes.end()});
    for (const auto& entry : save.files->entries()) {
        const auto name = lowerCase(entry.name);
        if (!name.ends_with(".dlv") && !name.ends_with(".ddm")) {
            continue;
        }
        const auto state = data::unpackMapEntry(save.files->data(entry), name);
        if (!state) {
            return state.error();
        }
        bringSeen(world, name, state.value());
    }
    world.clock().setTicks(save.party.ticks);
    world.held() =
        save.party.hand.number != 0 ? std::optional(rules::importItem(save.party.hand)) : std::nullopt;
    world.arriveFlying(save.party.flying);
    world.setVisitedHouses({});
    world.setVisitedPlaces({});
    if (const auto own = save.files->data(kOwnFile)) {
        readOwn(own.value(), world);
    }
    // The log of the game from its start, or, of a save without one (the
    // original's), one begun with the party as it is.
    if (const auto log = save.files->data(kLogFile)) {
        std::string text(log.value().size(), '\0');
        std::ranges::transform(log.value(), text.begin(),
                               [](std::byte b) { return std::to_integer<char>(b); });
        world.continueLog(stateOfLogText(text, static_cast<std::int64_t>(world.clock().ticks())), save.file,
                          logHash(text));
    } else {
        world.continueLog({}, save.file, logHash({}));
        world.logParty(/*newGame=*/false);
    }
    world.logOnMap(Action::Loaded, {{"name", save.header.name}});
    return {};
}

Result<std::vector<data::LodFile>> saveFiles(World& world, const MapSource& maps,
                                             const rules::CharacterRules& rules, const std::string& name) {
    // The files by their names, the order of the original's. It keeps a second
    // header behind them, of the game's start; the first one counts.
    std::map<std::string, std::vector<std::byte>> files;
    std::optional<std::vector<std::byte>> second;
    for (auto& file : maps.stateFiles()) {
        auto key = lowerCase(std::move(file.name));
        if (key == kHeaderFile && files.contains(key)) {
            second = std::move(file.bytes);
        } else if (!key.starts_with("lloyd")) {
            files.try_emplace(std::move(key), std::move(file.bytes));
        }
    }
    files.try_emplace("clock.bin", data::newClockSave());
    files.try_emplace("overlay.bin", data::newOverlaySave());

    const auto ticks = world.clock().ticks();
    auto header =
        data::writeSaveHeader({.name = name, .map = std::string(world.mapFile()), .ticks = ticks}, name);
    if (!header) {
        return header.error();
    }
    files.insert_or_assign(kHeaderFile, std::move(header).value());
    if (!second) {
        auto start = data::writeSaveHeader({.name = {}, .map = std::string(world.mapFile())}, name);
        if (!start) {
            return start.error();
        }
        second = std::move(start).value();
    }

    const auto partyBase = files.try_emplace(kPartyFile, data::newPartySave()).first->second;
    const auto before = data::parsePartySave(partyBase, kPartyFile);
    if (!before) {
        return before.error();
    }
    auto exported = exportParty(world.roster(), rules, before.value());
    if (!exported) {
        return exported.error();
    }
    auto& party = exported.value();
    exportBeacons(world.roster(), maps.mapFiles(), party);
    world.exportGoods(party);
    party.questBits.assign(world.questBits().begin(), world.questBits().end());
    party.autonotes.assign(world.autonotes().begin(), world.autonotes().end());
    const auto& placement = world.party();
    for (int axis = 0; axis < 3; ++axis) {
        party.position.at(static_cast<std::size_t>(axis)) =
            static_cast<std::int32_t>(std::lround(placement.position[axis]));
    }
    const auto turns = placement.yaw / (2.0f * std::numbers::pi_v<float>);
    party.yaw = static_cast<std::int32_t>(std::lround((turns - std::floor(turns)) * kSavedTurn) %
                                          static_cast<long>(kSavedTurn));
    party.pitch = 0;
    party.followers = static_cast<std::uint8_t>(
        std::min<std::size_t>(world.roster().followers.size(), std::numeric_limits<std::uint8_t>::max()));
    party.flying = world.flying();
    const auto& held = world.held();
    party.hand =
        !held ? data::SavedItem{}
              : rules::exportItem(*held, party.hand.number == held->number ? party.hand : data::SavedItem{});
    // Ours is counted as time passes.
    if (party.ticks != ticks) {
        party.wearCountedTo = ticks;
    }
    party.ticks = ticks;
    const auto date = world.clock().date();
    const int day = std::max(date.day - 1, 0);
    party.date = {.year = date.year,
                  .month = date.month,
                  .week = day / 7,
                  .day = day,
                  .hour = date.hour,
                  .minute = date.minute,
                  .second = date.second};
    auto partyBytes = data::writePartySave(party, partyBase, kPartyFile);
    if (!partyBytes) {
        return partyBytes.error();
    }
    files.insert_or_assign(kPartyFile, std::move(partyBytes).value());

    std::vector<data::SavedPerson> people;
    std::vector<std::byte> peopleBase(data::kPeopleSaveSize);
    if (const auto found = files.find(kPeopleFile); found != files.end()) {
        auto read = data::parsePeopleSave(found->second, kPeopleFile);
        if (!read) {
            return read.error();
        }
        people = std::move(read).value();
        peopleBase = found->second;
    } else {
        people = data::newPeople(maps.npcs());
    }
    world.exportPeople(people);
    auto peopleBytes = data::writePeopleSave(people, peopleBase, kPeopleFile);
    if (!peopleBytes) {
        return peopleBytes.error();
    }
    files.insert_or_assign(kPeopleFile, std::move(peopleBytes).value());

    files.insert_or_assign(kPictureFile, std::vector<std::byte>{}); // packSave's
    const auto& characters = world.roster().characters;
    for (std::size_t i = 0; i < characters.size(); ++i) {
        for (std::size_t slot = 0; slot < rules::Character::kBeacons; ++slot) {
            const auto& beacon = characters.at(i).beacons.at(slot);
            if (!beacon || beacon->picture.empty()) {
                continue;
            }
            auto file = beaconFile(i, slot);
            auto bytes = data::encodePcx(beacon->picture, file);
            if (!bytes) {
                return bytes.error();
            }
            files.insert_or_assign(std::move(file), std::move(bytes).value());
        }
    }

    if (auto own = writeOwn(world)) {
        files.insert_or_assign(kOwnFile, std::move(*own));
    } else {
        files.erase(kOwnFile);
    }
    // The log of the save it goes on from, as it is there, and what came since.
    std::string text;
    if (const auto& base = world.logBase()) {
        if (auto copied = logOfSave(*base); copied && logHash(*copied) == world.logBaseHash()) {
            text = std::move(*copied);
        } else {
            // That save gone: the party as its log left it, in one entry.
            const std::array entry{ActionEntry{.action = Action::Joined,
                                               .host = hostTime(),
                                               .ticks = world.clock().ticks(),
                                               .map = std::string(world.mapFile()),
                                               .changes = world.logBaseState()}};
            text = writeActionLog(entry);
        }
    }
    text += writeActionLog(world.actionLog().entries());
    if (text.empty()) {
        files.erase(kLogFile);
    } else {
        const auto bytes = std::as_bytes(std::span(text));
        files.insert_or_assign(kLogFile, std::vector<std::byte>(bytes.begin(), bytes.end()));
    }

    for (const auto& map : world.exportMaps()) {
        auto packed = data::packMapEntry(map.bytes, map.name);
        if (!packed) {
            return packed.error();
        }
        files.insert_or_assign(map.name, std::move(packed).value());
    }

    std::vector<data::LodFile> list;
    list.reserve(files.size() + 1);
    for (auto& [key, bytes] : files) {
        list.push_back({.name = key, .bytes = std::move(bytes)});
    }
    list.push_back({.name = kHeaderFile, .bytes = std::move(*second)});
    return list;
}

Result<std::vector<std::byte>> packSave(std::vector<data::LodFile> files, const core::Image& picture) {
    auto bytes = data::encodePcx(picture, kPictureFile);
    if (!bytes) {
        return bytes.error();
    }
    const auto place = std::ranges::find(files, kPictureFile, &data::LodFile::name);
    if (place == files.end()) {
        return makeError("no place for the picture among the save's files", kPictureFile);
    }
    place->bytes = std::move(bytes).value();
    return data::writeLod("MMVI", "newmaps for MMVI", "chapter", files);
}

Result<void> storeSave(const std::filesystem::path& file, std::span<const std::byte> bytes) {
    const auto fail = [&file](const std::string& what) { return makeError(what, file.generic_string()); };
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) {
        return fail(error.message());
    }
    auto beside = file;
    beside += ".tmp";
    bool written = false;
    {
        std::ofstream out(beside, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.close();
        written = !out.fail();
    }
    std::error_code ignored;
    if (!written) {
        std::filesystem::remove(beside, ignored);
        return fail("the save cannot be written");
    }
    std::filesystem::rename(beside, file, error);
    if (error) {
        std::filesystem::remove(beside, ignored);
        return fail(error.message());
    }
    return {};
}

} // namespace mm6r::game
