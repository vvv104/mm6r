// Whole saves: those of the original brought into a world and written again,
// and that of a game begun here.

#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/map_files.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/pcx.h"
#include "mm6r/data/people_save.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/save_file.h"
#include "mm6r/game/world.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <ostream>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::game::World;

namespace {

mm6r::rules::Ruleset rulesOf() {
    auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

// The original finds a name in any letter case, and writes it in either.
std::vector<std::string> namesOf(const LodArchive& archive) {
    std::vector<std::string> names;
    for (const auto& entry : archive.entries()) {
        auto& name = names.emplace_back(entry.name);
        std::ranges::transform(name, name.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        });
    }
    return names;
}

// Where two files of one size first differ, -1 nowhere.
std::ptrdiff_t firstDifference(std::span<const std::byte> one, std::span<const std::byte> other) {
    const auto [a, b] = std::ranges::mismatch(one, other);
    return a == one.end() && b == other.end() ? -1 : a - one.begin();
}

class TemporaryDir {
public:
    TemporaryDir() : m_path(std::filesystem::temp_directory_path() / "mm6r-test-save-file") {
        std::filesystem::remove_all(m_path);
    }
    TemporaryDir(const TemporaryDir&) = delete;
    TemporaryDir& operator=(const TemporaryDir&) = delete;
    TemporaryDir(TemporaryDir&&) = delete;
    TemporaryDir& operator=(TemporaryDir&&) = delete;
    ~TemporaryDir() {
        std::error_code ignored;
        std::filesystem::remove_all(m_path, ignored);
    }
    [[nodiscard]] const std::filesystem::path& path() const { return m_path; }

private:
    std::filesystem::path m_path;
};

} // namespace

TEST_CASE("storeSave puts the file in the place of the one there, nothing left beside it") {
    const TemporaryDir dir;
    const auto file = dir.path() / "Saves" / "save000.mm6";
    const std::vector<std::byte> first(100, std::byte{1});
    const std::vector<std::byte> second(10, std::byte{2});
    REQUIRE(mm6r::game::storeSave(file, first).ok());
    CHECK(std::filesystem::file_size(file) == 100);
    REQUIRE(mm6r::game::storeSave(file, second).ok());
    CHECK(std::filesystem::file_size(file) == 10);
    CHECK(std::distance(std::filesystem::directory_iterator(file.parent_path()),
                        std::filesystem::directory_iterator{}) == 1);
}

// Only to a temporary folder: the saves are the player's.
TEST_CASE("saves: the original's saves brought into the game are written as they were" *
          doctest::skip(!mm6r::test::hasSaves() || !mm6r::test::hasData())) {
    const auto rules = rulesOf();
    auto opened = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(opened.ok());
    auto& maps = opened.value();
    int saves = 0;
    for (const auto& entry : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (entry.path().extension() != ".mm6") {
            continue;
        }
        const auto file = entry.path().filename().string();
        CAPTURE(file);
        const auto save = mm6r::game::openSave(entry.path());
        REQUIRE(save.ok());
        const auto& before = save.value();
        maps.setSaved(before.files);
        World world(maps, rules.travel, rules.clock);
        REQUIRE(mm6r::game::bringSave(world, before, maps, rules.characters).ok());
        REQUIRE(world.enter(before.header.map, before.placement()).ok());
        const auto picture = mm6r::data::decodePcx(before.files->data("image.pcx").value(), "image.pcx");
        REQUIRE(picture.ok());
        auto files = mm6r::game::saveFiles(world, maps, rules.characters, "Written");
        REQUIRE(files.ok());
        const auto written = mm6r::game::packSave(std::move(files).value(), picture.value());
        REQUIRE(written.ok());

        const auto after = LodArchive::fromBytes(written.value(), file);
        REQUIRE(after.ok());
        // No mm6r.json: nothing for it; the log begun with the party as it was.
        auto names = namesOf(after.value());
        CHECK(std::erase(names, "mm6r-log.jsonl") == 1);
        CHECK(names == namesOf(*before.files));
        const auto log = after.value().data("mm6r-log.jsonl");
        REQUIRE(log.ok());
        std::string text(log.value().size(), ' ');
        std::ranges::transform(log.value(), text.begin(),
                               [](std::byte b) { return std::to_integer<char>(b); });
        const auto entries = mm6r::game::readActionLog(text);
        REQUIRE(entries.size() == 6);
        CHECK(entries[5].action == mm6r::game::Action::Loaded);
        CHECK(entries[0].action == mm6r::game::Action::Joined);
        CHECK(entries[0].map == world.mapFile());
        CHECK(entries[4].action == mm6r::game::Action::CharacterState);
        // The first has all of the party; nothing else changed it since.
        CHECK(entries[0].changes.contains("c0.level"));
        for (std::size_t n = 1; n < entries.size(); ++n) {
            CHECK(entries[n].changes.empty());
        }
        CHECK(mm6r::game::stateOfLog(entries, static_cast<std::int64_t>(world.clock().ticks())) ==
              world.partyStateNow());
        CHECK(world.unloggedChanges().empty());
        for (const auto* same : {"clock.bin", "overlay.bin", "npcdata.bin", "image.pcx"}) {
            CAPTURE(same);
            CHECK(firstDifference(after.value().data(same).value(), before.files->data(same).value()) == -1);
        }
        const auto header = mm6r::data::parseSaveHeader(after.value().data("header.bin").value(), file);
        REQUIRE(header.ok());
        CHECK(header.value().name == "Written");
        CHECK(header.value().ticks == before.party.ticks);
        const auto ours = after.value().data("party.bin").value();
        const auto theirs = before.files->data("party.bin").value();
        REQUIRE(ours.size() == theirs.size());
        std::vector<std::size_t> differ;
        for (std::size_t i = 0; i < ours.size(); ++i) {
            // The party looks straight on (0x38), and the place last drawn
            // (0x3C) and the height a fall is counted from (0x74) are where it is.
            const bool place = (i >= 0x38 && i < 0x50) || (i >= 0x74 && i < 0x78);
            if (!place && ours[i] != theirs[i]) {
                differ.push_back(i);
            }
        }
        CAPTURE(differ.size());
        CHECK((differ.empty() ? 0 : differ.front()) == 0);
        ++saves;
    }
    CHECK(saves > 0);
}

namespace {

// The log among the files of a save to be written.
std::string logIn(const std::vector<mm6r::data::LodFile>& files) {
    const auto log = std::ranges::find(files, std::string("mm6r-log.jsonl"), &mm6r::data::LodFile::name);
    if (log == files.end()) {
        return {};
    }
    std::string text(log->bytes.size(), '\0');
    std::ranges::transform(log->bytes, text.begin(), [](std::byte b) { return std::to_integer<char>(b); });
    return text;
}

} // namespace

TEST_CASE(
    "data: the log tells the party at any time: a change with no entry is found, a spell ended is not one" *
    doctest::skip(!mm6r::test::hasData())) {
    const auto rules = rulesOf();
    auto opened = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(opened.ok());
    World world(opened.value(), rules.travel, rules.clock);
    world.clock().setTime(0, rules.newGame.hour);
    REQUIRE(world.enterAtStart(rules.newGame.map).ok());
    world.roster().gold = 77;
    world.roster().characters[0].hitPoints = 30;
    world.setActionLog({});
    world.logAction(mm6r::game::Action::Joined);
    CHECK(world.actionLog().entries().front().changes.at("gold") == 77);
    CHECK(world.unloggedChanges().empty());

    world.roster().gold += 5;
    CHECK(world.unloggedChanges() == std::vector<std::string>{"gold: 77 -> 82"});
    world.logAction(mm6r::game::Action::Gold, {{"amount", std::int64_t{5}}});
    CHECK(world.unloggedChanges().empty());
    CHECK(world.actionLog().entries().back().changes == mm6r::game::PartyState{{"gold", 82}});

    // A spell on the first character till a time; past it the game takes it off.
    const auto cast = static_cast<std::int64_t>(world.clock().ticks());
    world.roster().characters[0].buffs[0] = {.expires = cast + 100, .power = 3, .mastery = 1};
    world.logAction(mm6r::game::Action::Cast, {{"character", std::int64_t{0}}});
    world.clock().setTicks(static_cast<std::uint64_t>(cast + 200));
    world.roster().characters[0].buffs[0] = {};
    CHECK(world.unloggedChanges().empty());
    const auto& entries = world.actionLog().entries();
    CHECK(mm6r::game::stateOfLog(entries, cast + 50).at("c0.buff.0.power") == 3);
    CHECK_FALSE(mm6r::game::stateOfLog(entries, cast + 200).contains("c0.buff.0.power"));
    CHECK(mm6r::game::stateOfLog(entries, cast + 200) == world.partyStateNow());
    CHECK(mm6r::game::stateOfLog(entries, cast + 200).at("c0.hp") == 30);
}

TEST_CASE("data: a game begun here is written with all that a save of the original has" *
          doctest::skip(!mm6r::test::hasData())) {
    const TemporaryDir dir;
    const auto file = dir.path() / "save000.mm6";
    const auto rules = rulesOf();
    auto opened = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(opened.ok());
    auto& maps = opened.value();
    World world(maps, rules.travel, rules.clock);
    world.clock().setTime(0, rules.newGame.hour);
    REQUIRE(world.enterAtStart(rules.newGame.map).ok());
    world.roster().gold = 77;
    world.roster().characters[0].name = "Someone";
    world.setQuestBits({3, 40});
    world.setFirstSky(rules.saves.firstSky);
    // Once played: an item in the hand, in the air, houses known by their
    // names, a spell cast instead of a blow.
    world.clock().setTicks(world.clock().ticks() + 1000);
    world.held() = mm6r::rules::CharacterItem{.number = 64, .flags = 1};
    world.setVisitedHouses({3, 92});
    world.setVisitedPlaces({{"outc3.odm", 77}});
    world.roster().characters[1].spells.assign(99, 0);
    world.roster().characters[1].spells[1] = 1;
    world.roster().characters[1].attackSpell = 2;
    world.setWeatherSeed(0x123456789ULL);
    world.logAction(mm6r::game::Action::Buy, {{"item", std::int64_t{465}}}); // the party as it is now
    const mm6r::core::Image picture(150, 112);
    auto files = mm6r::game::saveFiles(world, maps, rules.characters, "First");
    REQUIRE(files.ok());
    const auto written = mm6r::game::packSave(std::move(files).value(), picture);
    REQUIRE(written.ok());
    REQUIRE(mm6r::game::storeSave(file, written.value()).ok());

    const auto save = mm6r::game::openSave(file);
    REQUIRE(save.ok());
    const auto& read = save.value();
    CHECK(read.header.name == "First");
    CHECK(read.header.map == rules.newGame.map);
    CHECK(read.files->entries().size() == 76); // the original's 74, mm6r.json and mm6r-log.jsonl
    CHECK(read.party.hand.number == 64);
    CHECK(read.party.wearCountedTo == world.clock().ticks());
    CHECK_FALSE(read.party.flying);
    CHECK(read.files->data("clock.bin").value().size() == 40);
    CHECK(read.files->data("overlay.bin").value().size() == 1008);
    CHECK(read.files->data("npcdata.bin").value().size() == mm6r::data::kPeopleSaveSize);
    CHECK(read.party.gold == 77);
    CHECK(read.party.characters[0].name == "Someone");
    CHECK(read.party.questBits == std::vector<std::int32_t>{3, 40});
    CHECK(read.party.date.year == 1165);
    CHECK(read.party.date.hour == 9);
    CHECK(read.people.size() == mm6r::data::kSavedPeople);
    // The sky of the map the party is on, a texture the original finds; none
    // of one not visited.
    const auto bitmaps = LodArchive::open(*mm6r::test::dataPath() / "data" / "BITMAPS.LOD");
    REQUIRE(bitmaps.ok());
    CHECK(bitmaps.value().data(rules.saves.firstSky).ok());
    const auto skyOf = [&read](const std::string& map) {
        const auto bytes = mm6r::data::unpackMapEntry(read.files->data(map).value(), map);
        REQUIRE(bytes.ok());
        return mm6r::data::mapSky(mm6r::data::parseDdm(bytes.value(), map).value().time);
    };
    CHECK(skyOf("oute3.ddm") == rules.saves.firstSky);
    CHECK(skyOf("outd3.ddm").empty());

    // And the game goes on from it where it was.
    maps.setSaved(read.files);
    World again(maps, rules.travel, rules.clock);
    REQUIRE(mm6r::game::bringSave(again, read, maps, rules.characters).ok());
    REQUIRE(again.enter(read.header.map, read.placement()).ok());
    CHECK(again.clock().ticks() == world.clock().ticks());
    CHECK(again.roster().characters[0].name == "Someone");
    REQUIRE(again.held().has_value());
    CHECK(again.held()->number == 64);
    CHECK(again.visitedHouses() == std::set<std::uint32_t>{3, 92});
    CHECK(again.visitedPlaces() == std::set<World::VisitedPlace>{{"outc3.odm", 77}});
    // The log goes on from the save's, which keeps what came before: only the
    // load is kept, and it changed nothing of the party as the save's log left it.
    REQUIRE(again.actionLog().entries().size() == 1);
    CHECK(again.actionLog().entries().back().action == mm6r::game::Action::Loaded);
    CHECK(again.actionLog().entries().back().changes == mm6r::game::PartyState{});
    CHECK(again.logBase() == file);
    CHECK(again.unloggedChanges().empty());
    // Written on: the save's log and the load after it, all of the party told.
    auto onward = mm6r::game::saveFiles(again, maps, rules.characters, "Second");
    REQUIRE(onward.ok());
    const auto onwardLog = mm6r::game::readActionLog(logIn(onward.value()));
    REQUIRE(onwardLog.size() >= 2); // what the first map did as it loaded, if it changed the party
    CHECK(onwardLog[onwardLog.size() - 2].action == mm6r::game::Action::Buy);
    CHECK(onwardLog.back().action == mm6r::game::Action::Loaded);
    CHECK(mm6r::game::stateOfLog(onwardLog, static_cast<std::int64_t>(again.clock().ticks())) ==
          again.partyStateNow());
    // Once on disk, nothing of it is kept; the next save copies it from there.
    const auto second = dir.path() / "save001.mm6";
    const auto total = again.loggedTotal();
    const auto hash = mm6r::game::logHashOf(onward.value());
    const auto packed = mm6r::game::packSave(std::move(onward).value(), picture);
    REQUIRE(packed.ok());
    REQUIRE(mm6r::game::storeSave(second, packed.value()).ok());
    again.logStored(second, total, hash);
    CHECK(again.actionLog().entries().empty());
    CHECK(again.logBase() == second);
    again.roster().gold += 3;
    again.logAction(mm6r::game::Action::Gold, {{"amount", std::int64_t{3}}});
    auto third = mm6r::game::saveFiles(again, maps, rules.characters, "Third");
    REQUIRE(third.ok());
    const auto thirdLog = mm6r::game::readActionLog(logIn(third.value()));
    REQUIRE(thirdLog.size() == onwardLog.size() + 1);
    CHECK(thirdLog.back().changes == mm6r::game::PartyState{{"gold", again.roster().gold}});
    CHECK(mm6r::game::stateOfLog(thirdLog, static_cast<std::int64_t>(again.clock().ticks())) ==
          again.partyStateNow());
    // That save written over by another: its log is not taken (its hash is not
    // the one written), the party as it was before in one entry in its place.
    std::filesystem::copy_file(file, second, std::filesystem::copy_options::overwrite_existing);
    auto fourth = mm6r::game::saveFiles(again, maps, rules.characters, "Fourth");
    REQUIRE(fourth.ok());
    const auto fourthLog = mm6r::game::readActionLog(logIn(fourth.value()));
    REQUIRE(fourthLog.size() == 2);
    CHECK(fourthLog.front().action == mm6r::game::Action::Joined);
    CHECK(mm6r::game::stateOfLog(fourthLog, static_cast<std::int64_t>(again.clock().ticks())) ==
          again.partyStateNow());
    CHECK(again.roster().characters[1].attackSpell == 2);
    CHECK(again.roster().characters[0].attackSpell == 0);
    CHECK(again.weatherSeed() == 0x123456789ULL);
    CHECK_FALSE(again.flying());

    // One saved in the air is there again.
    auto flown = read;
    flown.party.flying = true;
    REQUIRE(mm6r::game::bringSave(again, flown, maps, rules.characters).ok());
    REQUIRE(again.enter(read.header.map, read.placement()).ok());
    CHECK(again.flying());
    CHECK(glm::distance(again.party().position, world.party().position) < 1.0f);
}

TEST_CASE("data: the world tells before the party leaves a map, not as it stays or first enters one" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto rules = rulesOf();
    auto opened = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(opened.ok());
    World world(opened.value(), rules.travel, rules.clock);
    world.clock().setTime(0, rules.newGame.hour);
    std::vector<std::pair<std::string, std::uint64_t>> left;
    world.setLeavingMap([&] { left.emplace_back(world.mapFile(), world.clock().ticks()); });
    REQUIRE(world.enterAtStart("oute3.odm").ok());
    CHECK(left.empty());
    const auto before = world.clock().ticks();
    REQUIRE(world.travel("OutE3.odm", 1, world.party()).ok());
    CHECK(left.empty());
    const auto later = world.clock().ticks();
    CHECK(later > before);
    REQUIRE(world.travel("outd3.odm", 2, world.party()).ok());
    REQUIRE(left.size() == 1);
    CHECK(left[0].first == "oute3.odm");
    CHECK(left[0].second == later); // the days of the journey not passed yet
}
