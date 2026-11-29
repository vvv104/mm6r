#include "mm6r/data/item_table.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/party_creation.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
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
    // Measured on the original's window: Zoltan's body (the 8th) has its free arm at 585, 104.
    REQUIRE(f.creation.bareArms.size() == 12);
    REQUIRE(f.creation.bareArms[7].has_value());
    CHECK((*f.creation.bareArms[7])[0] == 585);
    CHECK((*f.creation.bareArms[7])[1] == 104);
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
    const auto made = party.make(1165, [&next](std::size_t count) { return next++ % count; }, items);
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
