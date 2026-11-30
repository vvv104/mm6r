#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/data/item_table.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/party_creation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

using mm6r::rules::PartyCreation;
using mm6r::rules::Statistic;

namespace {

std::string mm6Text() {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Fixture {
    mm6r::rules::CharacterRules rules = mm6r::rules::parseCharacterRules(mm6Text(), "mm6.json").value();
    mm6r::rules::PartyCreationRules creation = mm6r::rules::parsePartyCreation(mm6Text(), "mm6.json").value();
};

// The first item `key` gives by mm6.json.
std::int32_t itemOf(const mm6r::rules::PartyCreationRules& creation, const std::string& key) {
    const auto& by = creation.startItems.bySkill;
    const auto found = std::ranges::find_if(by, [&key](const auto& entry) { return entry.first == key; });
    REQUIRE(found != by.end());
    return found->second.at(0).at(0);
}

// Items of our own kinds under the numbers mm6.json gives: the ring, the
// worn of a made party, the leader's and those of the skills the default
// party has.
struct Items {
    mm6r::data::ItemTable items;
    mm6r::data::RandomItemTable random;
    std::int32_t ring = 900;

    explicit Items(const mm6r::rules::PartyCreationRules& creation) {
        std::string text = "Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n";
        const auto row = [&text](std::int32_t number, const char* stat) {
            text += std::format("{}\tp\tn\t1\t{}\tMisc\t0\t0\r\n", number, stat);
        };
        row(ring, creation.startItems.ringEquipStat.c_str());
        row(creation.startItems.createdWears.at(0), "Weapon");
        row(creation.startItems.leader.at(0), "Mscroll");
        row(itemOf(creation, "shield"), "Shield");
        row(itemOf(creation, "chain"), "Armor");
        row(itemOf(creation, "water"), "Book");
        items = mm6r::data::ItemTable::parse(mm6r::data::TabTable::parse(text, "ITEMS.TXT").value());
        random.items = {{.number = ring, .chance = {0, 10, 0, 0, 0, 0}}};
    }
};

// What is in `character`'s bag, by number.
bool carries(const mm6r::rules::Character& character, std::int32_t number) {
    return std::ranges::any_of(character.inventory, [&](std::int32_t cell) {
        return cell > 0 && character.items.at(static_cast<std::size_t>(cell) - 1).number == number;
    });
}

std::int32_t worn(const mm6r::rules::Character& character, mm6r::rules::EquipmentSlot slot) {
    const auto* item = character.equipped(slot);
    return item != nullptr ? item->number : 0;
}

} // namespace

TEST_CASE("parsePartyCreation reads the creation of rules/mm6.json") {
    const Fixture f;
    CHECK(f.creation.bonusPoints == 50);
    CHECK(f.creation.maximum == 25);
    REQUIRE(f.creation.party.size() == 4);
    CHECK(f.creation.party[0].classKey == "paladin");
    CHECK(f.creation.faces.size() == 12);
    // Read from the exe and the original's saves: born 1139 to 1144, 1165 the first year.
    CHECK(f.creation.ages[0] == 21);
    CHECK(f.creation.ages[1] == 26);
    CHECK(f.creation.experience[0] == 251);
    CHECK(f.creation.experience[1] == 350);
    CHECK(f.creation.firstSpells.size() == 9);
    CHECK_FALSE(mm6r::rules::parsePartyCreation(R"({"partyCreation": {}})", "a.json").ok());
}

TEST_CASE("the creation of a party spends points within the bounds") {
    const Fixture f;
    PartyCreation party(f.rules, f.creation, {"Ann", "Bo", "Cy", "Di"});
    CHECK(party.pool() == 50);
    const auto& paladin = party.characters()[0];
    CHECK(f.rules.classes[paladin.classLine].key == "paladin");
    CHECK(paladin.name == "Ann");
    const auto might = static_cast<std::size_t>(Statistic::Might);
    CHECK(paladin.statistics[might] == 14);
    // Down to 2 below the start, each point back into the pool.
    CHECK(party.lower(0, Statistic::Might));
    CHECK(party.lower(0, Statistic::Might));
    CHECK_FALSE(party.lower(0, Statistic::Might));
    CHECK(party.pool() == 52);
    // Up to 25.
    for (int i = 0; i < 13; ++i) {
        CHECK(party.raise(0, Statistic::Might));
    }
    CHECK(paladin.statistics[might] == 25);
    CHECK_FALSE(party.raise(0, Statistic::Might));
    CHECK(party.pool() == 39);
    // Another class: the points come back, the statistics start over.
    party.setClass(0, 0);
    CHECK(party.pool() == 50);
    CHECK(f.rules.classes[party.characters()[0].classLine].key == "knight");
}

TEST_CASE("each picks two skills offered to its class before the party can start") {
    const Fixture f;
    PartyCreation party(f.rules, f.creation, {"Ann", "Bo", "Cy", "Di"});
    const auto offered = party.offeredSkills(0);
    REQUIRE(offered.size() >= 2);
    CHECK(party.startSkills(0).size() == 2);
    CHECK_FALSE(party.pick(0, party.startSkills(0)[0])); // not offered: it starts with it
    CHECK(party.pick(0, offered[0]));
    CHECK_FALSE(party.pick(0, offered[0])); // already picked
    CHECK(party.pick(0, offered[1]));
    CHECK_FALSE(party.pick(0, offered[2])); // no pick left
    party.unpick(0, 0);
    CHECK(party.pick(0, offered[2]));
    CHECK_FALSE(party.ready());
    for (std::size_t c = 1; c < 4; ++c) {
        const auto skills = party.offeredSkills(c);
        party.pick(c, skills[0]);
        party.pick(c, skills[1]);
    }
    CHECK_FALSE(party.ready()); // 50 points left
    for (int i = 0; i < 50; ++i) {
        party.raise(static_cast<std::size_t>(i % 4), static_cast<Statistic>(i % 7));
    }
    CHECK(party.pool() == 0);
    CHECK(party.ready());

    const mm6r::data::ItemTable items;
    std::size_t next = 0;
    const auto made =
        party.make(1165, [&next](std::size_t count) { return next++ % count; }, {.items = &items}, {});
    CHECK(made[0].name == "Ann");
    CHECK(made[0].level == 1);
    const auto skill = static_cast<std::size_t>(offered[2]);
    CHECK(made[0].skills[skill].level == 1);
    CHECK(made[0].skills[skill].mastery == mm6r::rules::Mastery::Basic);
    CHECK(1165 - made[0].birthYear >= 21);
    CHECK(1165 - made[0].birthYear <= 26);
    CHECK(made[0].experience >= 251);
    // Each knows the first spell of each school it has (read from the exe).
    for (const auto& character : made) {
        for (const auto& [key, spell] : f.creation.firstSpells) {
            const auto index = f.rules.skillIndex(key);
            const bool has = index >= 0 && character.skills[static_cast<std::size_t>(index)].level > 0;
            const bool knows = spell <= character.spells.size() && character.spells[spell - 1] != 0;
            CHECK(has == knows);
        }
    }
    CHECK(made[0].hitPoints > 0);
    CHECK(made[0].items.size() == mm6r::rules::kItemSlots);
}

TEST_CASE("a name not typed follows the face; the picks stand in the order of the skills") {
    const Fixture f;
    PartyCreation party(f.rules, f.creation, {"Ann", "Bo", "Cy", "Di"});
    const auto name = [](int sex) { return std::string(sex == 0 ? "Man" : "Woman"); };
    party.setFace(0, 7, name);
    CHECK(party.characters()[0].name == "Man");
    party.setFace(0, 8, name);
    CHECK(party.characters()[0].name == "Woman");
    party.setName(0, "Zed");
    party.setFace(0, 1, name);
    CHECK(party.characters()[0].name == "Zed");
    CHECK(party.characters()[0].face == 1);

    const auto offered = party.offeredSkills(0);
    REQUIRE(offered.size() >= 2);
    CHECK(party.pick(0, offered[1]));
    CHECK(party.pick(0, offered[0]));
    CHECK(party.characters()[0].picks ==
          std::vector<int>{static_cast<int>(offered[0]), static_cast<int>(offered[1])});
    party.unpick(0, 0);
    CHECK(party.characters()[0].picks == std::vector<int>{static_cast<int>(offered[1]), -1});

    party.setFace(1, 9);
    const mm6r::data::ItemTable items;
    const auto made = party.make(1165, [](std::size_t) { return std::size_t{0}; }, {.items = &items}, {});
    CHECK(made[0].sex == 0);
    CHECK(made[1].sex == 1);
}

TEST_CASE("Quick Start: the four with the exe's statistics and picks, ready to start") {
    const Fixture f;
    REQUIRE(f.creation.quickStart.size() == 4);
    const auto party = mm6r::rules::quickStartParty(f.rules, f.creation, {"A", "B", "C", "D"});
    CHECK(party.ready());
    const auto& paladin = party.characters()[0];
    CHECK(paladin.statistics[static_cast<std::size_t>(Statistic::Might)] == 17);
    CHECK(paladin.statistics[static_cast<std::size_t>(Statistic::Speed)] == 13);
    CHECK(paladin.statistics[static_cast<std::size_t>(Statistic::Accuracy)] == 15);
    const auto shield = f.rules.skillIndex("shield");
    REQUIRE(shield >= 0);
    CHECK(std::ranges::find(paladin.picks, shield) != paladin.picks.end());
    const auto& archer = party.characters()[1];
    CHECK(archer.statistics[static_cast<std::size_t>(Statistic::Accuracy)] == 17);
    CHECK(archer.name == "B");
}

TEST_CASE("parsePartyCreation reads what a new party starts with") {
    const Fixture f;
    const auto& start = f.creation.startItems;
    CHECK(start.ringLevel == 2);
    CHECK(start.ringEquipStat == "Ring");
    CHECK(start.createdWears.size() == 1);
    CHECK(start.leader.size() == 1);
    const auto meditation =
        std::ranges::find_if(start.bySkill, [](const auto& entry) { return entry.first == "meditation"; });
    REQUIRE(meditation != start.bySkill.end());
    REQUIRE(meditation->second.size() == 2); // a bottle and one of three herbs
    CHECK(meditation->second[1].size() == 3);
    CHECK_FALSE(mm6r::rules::parsePartyCreation(
                    R"({"partyCreation": {"bonusPoints": 1, "startItems": {"ringLevel": 2}}})", "a.json")
                    .ok());
}

TEST_CASE("Quick Start's party wears its skills' items; a made one carries them and wears the club") {
    const Fixture f;
    const Items kinds(f.creation);
    const mm6r::rules::ItemTables tables{.items = &kinds.items, .random = &kinds.random};
    const auto shape = [](std::int32_t) { return mm6r::rules::ItemShape{}; };
    const auto random = [](std::size_t) -> std::size_t { return 0; };
    using mm6r::rules::EquipmentSlot;
    const auto shield = itemOf(f.creation, "shield");
    const auto chain = itemOf(f.creation, "chain");
    const auto letter = f.creation.startItems.leader[0];

    const auto quick = mm6r::rules::quickStartParty(f.rules, f.creation, {"A", "B", "C", "D"})
                           .make(1165, random, tables, shape);
    const auto& paladin = quick[0];
    CHECK(worn(paladin, EquipmentSlot::OffHand) == shield);
    CHECK(worn(paladin, EquipmentSlot::Armor) == chain);
    CHECK(worn(paladin, EquipmentSlot::MainHand) != f.creation.startItems.createdWears[0]);
    // The ring in the first cell; the letter the first's only.
    REQUIRE(paladin.inventory[0] > 0);
    CHECK(paladin.items.at(static_cast<std::size_t>(paladin.inventory[0]) - 1).number == kinds.ring);
    CHECK(carries(paladin, letter));
    CHECK_FALSE(carries(quick[1], letter));
    // The sorcerer carries the water book; all identified.
    CHECK(carries(quick[3], itemOf(f.creation, "water")));
    for (const auto& character : quick) {
        for (const auto& item : character.items) {
            CHECK((item.number == 0 || (item.flags & mm6r::rules::kIdentified) != 0));
        }
    }

    PartyCreation made(f.rules, f.creation, {"A", "B", "C", "D"});
    REQUIRE(made.pick(0, static_cast<std::size_t>(f.rules.skillIndex("shield"))));
    const auto party = made.make(1165, random, tables, shape);
    CHECK(worn(party[0], EquipmentSlot::MainHand) == f.creation.startItems.createdWears[0]);
    CHECK(worn(party[0], EquipmentSlot::OffHand) == 0);
    CHECK(carries(party[0], shield));
    CHECK(carries(party[0], letter));
}
