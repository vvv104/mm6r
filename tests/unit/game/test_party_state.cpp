#include "mm6r/game/party_state.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

using mm6r::game::Party;
using mm6r::game::PartyState;

TEST_CASE("The party's state names what a player sees, the zeros left out") {
    Party party;
    party.gold = 120;
    party.food = 7;
    party.reputation = -50;
    party.buffs[3] = {.expires = 9000, .power = 5, .mastery = 2, .caster = 1, .free = false};
    auto& first = party.characters[1];
    first.hitPoints = 30;
    first.statistics[0] = 15;
    first.statisticBonuses[0] = 2;
    first.level = 4;
    first.experience = 1500;
    first.skills = {{}, {.level = 3, .mastery = mm6r::rules::Mastery::Expert}};
    first.giveAward(9);
    first.conditions[2] = 777;
    first.buffs[1] = {.expires = 5000, .power = 3, .mastery = 1, .caster = 0, .free = true};
    first.items = {{.number = 12, .bonus = 1, .flags = mm6r::rules::kIdentified}, {.number = 80}};
    first.inventory[17] = 1;
    first.equipment[1] = 2;
    first.recovery = 40; // a moment's: not kept

    const auto state = mm6r::game::partyState(
        party, {12}, {3},
        mm6r::rules::CharacterItem{.number = 12, .bonus = 1, .flags = mm6r::rules::kIdentified});
    CHECK(state.at("gold") == 120);
    CHECK(state.at("food") == 7);
    CHECK(state.at("reputation") == -50);
    CHECK(state.at("quest.12") == 1);
    CHECK(state.at("autonote.3") == 1);
    CHECK(state.at("buff.3.expires") == 9000);
    CHECK(state.at("buff.3.power") == 5);
    CHECK(state.at("buff.3.caster") == 1);
    CHECK(state.at("c1.hp") == 30);
    CHECK(state.at("c1.stat.0") == 15);
    CHECK(state.at("c1.statBonus.0") == 2);
    CHECK(state.at("c1.level") == 4);
    CHECK(state.at("c1.experience") == 1500);
    CHECK(state.at("c1.skill.1.level") == 3);
    CHECK(state.at("c1.skill.1.mastery") == 2);
    CHECK(state.at("c1.award.9") == 1);
    CHECK(state.at("c1.condition.2") == 777);
    CHECK(state.at("c1.buff.1.expires") == 5000);
    CHECK(state.at("c1.buff.1.free") == 1);
    // The items the party's, how many of each: the one in the hand too,
    // identified or not alike.
    CHECK(state.at("item.12.1.0.0.0.0.0") == 2);
    CHECK_FALSE(state.contains("item.12.1.0.0.0.1.0"));
    CHECK(state.at("item.80.0.0.0.0.0.0") == 1);
    CHECK_FALSE(state.contains("bank"));
    CHECK_FALSE(state.contains("c1.recovery"));
    CHECK_FALSE(state.contains("c1.skill.0.level"));
    CHECK_FALSE(state.contains("c0.hp"));
}

TEST_CASE("The changes from one state to the next make it again") {
    const PartyState before{{"gold", 100}, {"c0.hp", 20}, {"c0.bag.3.number", 12}};
    const PartyState after{{"gold", 80}, {"c0.hp", 20}, {"c0.worn.1.number", 12}};
    const auto changes = mm6r::game::stateChanges(before, after);
    CHECK(changes == PartyState{{"gold", 80}, {"c0.bag.3.number", 0}, {"c0.worn.1.number", 12}});
    auto made = before;
    mm6r::game::applyChanges(made, changes);
    CHECK(made == after);
    CHECK(mm6r::game::stateMismatches(after, made).empty());
}

TEST_CASE("Spells ended by a time are gone from the state then") {
    const PartyState state{{"buff.2.expires", 1000}, {"buff.2.power", 4}, {"c3.buff.5.expires", 2000},
                           {"c3.buff.5.mastery", 1}, {"c3.hp", 9},        {"c3.condition.1", 1500}};
    const auto early = mm6r::game::stateAt(state, 1000);
    CHECK(early == state); // ended only past it
    const auto later = mm6r::game::stateAt(state, 1500);
    CHECK(later ==
          PartyState{
              {"c3.buff.5.expires", 2000}, {"c3.buff.5.mastery", 1}, {"c3.hp", 9}, {"c3.condition.1", 1500}});
    const auto last = mm6r::game::stateAt(state, 2001);
    CHECK(last == PartyState{{"c3.hp", 9}, {"c3.condition.1", 1500}});
}

TEST_CASE("What differs between two states is said by name") {
    const PartyState expected{{"gold", 100}, {"c0.hp", 20}};
    const PartyState actual{{"gold", 90}, {"c1.sp", 4}, {"c0.hp", 20}};
    CHECK(mm6r::game::stateMismatches(expected, actual) ==
          std::vector<std::string>{"c1.sp: 0 -> 4", "gold: 100 -> 90"});
}

TEST_CASE("Where an item lies or who carries it changes nothing of the party's state") {
    Party party;
    party.characters[0].items = {{.number = 12}};
    party.characters[0].inventory[3] = 1;
    const auto before = mm6r::game::partyState(party, {}, {});
    // Worn instead...
    party.characters[0].inventory[3] = 0;
    party.characters[0].equipment[1] = 1;
    CHECK(mm6r::game::partyState(party, {}, {}) == before);
    // ...with another...
    party.characters[0].items.clear();
    party.characters[0].equipment[1] = 0;
    party.characters[2].items = {{.number = 12}};
    party.characters[2].inventory[40] = 1;
    CHECK(mm6r::game::partyState(party, {}, {}) == before);
    // ...or in the hand.
    party.characters[2].items.clear();
    party.characters[2].inventory[40] = 0;
    CHECK(mm6r::game::partyState(party, {}, {}, mm6r::rules::CharacterItem{.number = 12}) == before);
}
