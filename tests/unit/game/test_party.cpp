#include "mm6r/data/lod_archive.h"
#include "mm6r/data/party_save.h"
#include "mm6r/game/party.h"
#include "mm6r/rules/classes.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <set>
#include <string>
#include <vector>

#include "support/data_path.h"

TEST_CASE("importParty takes the characters, gold and food of a save") {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    mm6r::data::SavedParty saved;
    saved.gold = 200;
    saved.bankGold = 50;
    saved.food = 7;
    const std::array<const char*, 4> names = {"Ann", "Bo", "Cy", "Di"};
    for (std::size_t i = 0; i < saved.characters.size(); ++i) {
        saved.characters[i].name = names[i];
        saved.characters[i].classIndex = static_cast<std::uint8_t>(3 * i);
        saved.characters[i].levelBase = 1;
    }
    const auto party = mm6r::game::importParty(saved, rules);
    REQUIRE(party.ok());
    CHECK(party.value().gold == 200);
    CHECK(party.value().bankGold == 50);
    CHECK(party.value().food == 7);
    CHECK(party.value().characters[3].name == "Di");
    CHECK(rules.classes[party.value().characters[3].classLine].key == "paladin");
    saved.characters[1].classIndex = 40;
    CHECK_FALSE(mm6r::game::importParty(saved, rules).ok());
}

TEST_CASE("exportParty writes what importParty read, and what changed since") {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    mm6r::data::SavedParty before;
    before.ticks = 4321; // the world's: kept
    for (auto& character : before.characters) {
        character.name = "Ann";
        character.levelBase = 1;
    }
    auto party = mm6r::game::importParty(before, rules).value();
    party.gold = 5'000'000'000; // more than a save holds
    party.food = 9;
    party.deaths = 2;
    party.prisonTerms = 3;
    party.arenaWins = {1, 0, 4, 255};
    party.buffs[2] = {.expires = 1000, .power = 3, .mastery = 2, .caster = 1, .free = true};
    party.hirelings[1] =
        mm6r::game::Hireling{.name = "Tom", .picture = 12, .profession = 4, .npc = 0, .acted = true};
    auto& ann = party.characters[0];
    ann.classLine = 1;
    ann.tier = 2;
    ann.statistics[static_cast<std::size_t>(mm6r::rules::Statistic::Accuracy)] = 17;
    ann.skills[3] = {.level = 5, .mastery = mm6r::rules::Mastery::Master};
    ann.items = {{.number = 140, .charges = 11, .flags = 1, .maxCharges = 20}, {.number = 64}};
    ann.equipment[1] = 2;
    ann.inventory[0] = 1;
    ann.eventBits = {9, 4000}; // the second has no place in a save
    ann.castsToday = {{88, 2}, {98, 1}};
    ann.recovery = 70;
    party.dayCounters[3] = 99;

    const auto saved = mm6r::game::exportParty(party, rules, before);
    REQUIRE(saved.ok());
    CHECK(saved.value().ticks == 4321);
    CHECK(saved.value().deaths == 2);
    CHECK(saved.value().gold == 2'147'483'647);
    CHECK(saved.value().characters[0].classIndex == 5);
    CHECK(saved.value().characters[0].skills[3] == 0x85);
    CHECK(saved.value().characters[0].items.size() == mm6r::data::SavedCharacter::kItems);
    CHECK(saved.value().characters[0].items[0].maxCharges == 20);
    CHECK(saved.value().characters[0].items[1].bodyLocation == 2); // worn in slot 1
    REQUIRE(saved.value().hirelings[1].has_value());
    CHECK(saved.value().hirelings[1]->flags == 0x80);

    const auto again = mm6r::game::importParty(saved.value(), rules);
    REQUIRE(again.ok());
    CHECK(again.value().food == 9);
    CHECK(again.value().deaths == 2);
    CHECK(again.value().prisonTerms == 3);
    CHECK(again.value().arenaWins == party.arenaWins);
    CHECK(again.value().buffs[2].power == 3);
    CHECK(again.value().buffs[2].free);
    CHECK(again.value().hirelings[1]->name == "Tom");
    CHECK(again.value().characters[0].statistics == ann.statistics);
    CHECK(again.value().characters[0].tier == 2);
    CHECK(again.value().characters[0].eventBits == std::set<std::int32_t>{9});
    CHECK(again.value().characters[0].castsToday == ann.castsToday);
    CHECK(again.value().characters[0].recovery == 70);
    CHECK(again.value().dayCounters[3] == 99);

    // A book never opened is open at the first school known, as a new game
    // of the original has it; one opened stays where it was.
    ann.spellbookSchool.reset();
    ann.skills[16] = {.level = 1, .mastery = mm6r::rules::Mastery::Basic}; // Spirit
    ann.skills[18] = {.level = 1, .mastery = mm6r::rules::Mastery::Basic}; // Body
    CHECK(mm6r::game::exportParty(party, rules, before).value().characters[0].spellbookSchool == 4);
    ann.spellbookSchool = 6;
    CHECK(mm6r::game::exportParty(party, rules, before).value().characters[0].spellbookSchool == 6);

    ann.items.resize(mm6r::data::SavedCharacter::kItems + 1);
    CHECK_FALSE(mm6r::game::exportParty(party, rules, before).ok());
}

TEST_CASE("exportBeacons writes the beacons importBeacons read, and those set since") {
    const std::vector<std::string> maps{"d01.blv", "oute3.odm"};
    mm6r::data::SavedParty saved;
    saved.characters[1].beacons[2] = {
        .expires = 500, .position = {1, -2, 3}, .yaw = 1536, .pitch = 40, .unknown = 5, .map = 1};
    saved.characters[1].beacons[3] = {.expires = 500, .map = 2}; // no such map
    mm6r::game::Party party;
    mm6r::game::importBeacons(party, saved, maps, [](std::size_t character, std::size_t slot) {
        return mm6r::core::Image(static_cast<std::uint32_t>((character * 10) + slot), 1);
    });
    auto& beacons = party.characters[1].beacons;
    REQUIRE(beacons[2].has_value());
    CHECK(beacons[2]->map == "oute3.odm");
    const std::array<float, 3> at{1.0f, -2.0f, 3.0f};
    CHECK(beacons[2]->at == at);
    CHECK(beacons[2]->yaw == doctest::Approx(4.712389));
    CHECK(beacons[2]->picture.width() == 12);
    CHECK_FALSE(beacons[3].has_value());
    CHECK_FALSE(beacons[0].has_value());

    beacons[0] = mm6r::rules::Character::Beacon{
        .expires = 900, .map = "d01.blv", .at = {9.6f, 0.0f, 0.0f}, .yaw = -1.5707964f, .picture = {}};
    mm6r::game::exportBeacons(party, maps, saved);
    const auto& written = saved.characters[1].beacons;
    CHECK(written[2].yaw == 1536);
    CHECK(written[2].pitch == 40); // as it was
    CHECK(written[2].unknown == 5);
    CHECK(written[0].expires == 900);
    CHECK(written[0].position[0] == 10);
    CHECK(written[0].yaw == 1536);
    CHECK(written[0].map == 0);
    CHECK(written[3].expires == 0);
}

TEST_CASE("saves: every party of the original's saves goes into the game and back unchanged" *
          doctest::skip(!mm6r::test::hasSaves())) {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    int saves = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto name = file.path().filename().string();
        CAPTURE(name);
        const auto save = mm6r::data::LodArchive::open(file.path());
        REQUIRE(save.ok());
        const auto bytes = save.value().data("party.bin");
        REQUIRE(bytes.ok());
        const auto before = mm6r::data::parsePartySave(bytes.value(), name);
        REQUIRE(before.ok());
        const auto party = mm6r::game::importParty(before.value(), rules);
        REQUIRE(party.ok());
        const auto after = mm6r::game::exportParty(party.value(), rules, before.value());
        REQUIRE(after.ok());
        const auto was = mm6r::data::writePartySave(before.value(), bytes.value(), name);
        const auto is = mm6r::data::writePartySave(after.value(), bytes.value(), name);
        REQUIRE(was.ok());
        REQUIRE(is.ok());
        const auto differ = std::ranges::mismatch(was.value(), is.value()).in1 - was.value().begin();
        CHECK(differ == static_cast<std::ptrdiff_t>(was.value().size()));
        ++saves;
    }
    CHECK(saves > 0);
}
