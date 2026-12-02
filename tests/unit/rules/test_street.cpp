#include "mm6r/rules/street.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

using mm6r::rules::StreetMood;
using mm6r::rules::StreetRules;
using mm6r::rules::StreetWay;

namespace {

StreetRules streetRules() {
    return mm6r::rules::loadStreetRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
}

} // namespace

TEST_CASE("The people of the street: the peasant families, made with a name, portrait, reputation and "
          "profession, read from the exe") {
    const auto rules = streetRules();
    CHECK(mm6r::rules::isStreetKind(rules, 121));
    CHECK(mm6r::rules::isStreetKind(rules, 135));
    CHECK_FALSE(mm6r::rules::isStreetKind(rules, 127)); // family 42
    CHECK(rules.menPortraits.size() == 120);
    CHECK(rules.womenPortraits.size() == 66);
    const std::vector<std::string> men{"Aaron", "Abe"};
    const std::vector<std::string> women{"Alice"};
    const std::vector<std::pair<std::uint32_t, int>> chances{{1, 0}, {2, 10}};
    std::mt19937 random(1);
    for (int i = 0; i < 20; ++i) {
        const auto woman = mm6r::rules::makeStreetPerson(rules, 121, men, women, chances, random);
        CHECK(woman.sex == 1);
        CHECK(woman.name == "Alice");
        CHECK(std::ranges::find(rules.womenPortraits, woman.picture) != rules.womenPortraits.end());
        CHECK(woman.profession == 2); // the only one with a chance
        CHECK((woman.reputation == 0 || woman.reputation == 200 || woman.reputation == -300 ||
               woman.reputation == 400 || woman.reputation == -600));
    }
    const auto man = mm6r::rules::makeStreetPerson(rules, 133, men, women, chances, random);
    CHECK(man.sex == 0);
}

TEST_CASE(
    "The people of the street talk by reputation, else refuse; their greeting rows, read from the exe") {
    const auto rules = streetRules();
    CHECK(mm6r::rules::willTalk(-50, 0));
    CHECK(mm6r::rules::willTalk(300, 200));
    CHECK_FALSE(mm6r::rules::willTalk(100, 200));  // not further from 0
    CHECK_FALSE(mm6r::rules::willTalk(-300, 200)); // not the same sign
    CHECK_FALSE(mm6r::rules::talks(StreetMood::Begged, 300, 0));
    CHECK(mm6r::rules::talks(StreetMood::Threatened, -300, 200));
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, 0, 0, false) == 6); // a party of no fame
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, 0, 0, true) == 1);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::Met, 0, 0, true) == 2);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, 1200, 400, true) == 9);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, -1200, -400, true) == 8);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, -1200, 400, true) == 7);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, 1200, -400, true) == 10);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, -100, 200, true) == 11);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::Met, -100, 200, true) == 15);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, 100, -300, true) == 12);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::New, 100, 200, true) == 13);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::Met, -100, -300, true) == 18);
    CHECK(mm6r::rules::greetingRow(rules, StreetMood::Bribed, 0, 200, true) == 4);
}

TEST_CASE(
    "Begging, bribing, threatening: the diplomacy, the price and the reputation lost, read from the exe") {
    const auto rules = streetRules();
    const std::vector<std::uint32_t> counselor{23};
    CHECK(mm6r::rules::diplomacy(rules, 3, 1, counselor) == 14); // (3 + 4) x 2
    CHECK(mm6r::rules::diplomacy(rules, 3, 3, {}) == 12);        // a master: x 4
    CHECK(mm6r::rules::diplomacy(rules, 0, 0, {}) == 0);
    CHECK(mm6r::rules::bribePrice(rules, 0, 0) == 50);
    CHECK(mm6r::rules::bribePrice(rules, 20, 2) == 120); // 80 x 3 x 50 / 100
    CHECK(mm6r::rules::bribePrice(rules, 90, 0) == 10);  // at least 10
    CHECK(mm6r::rules::reputationLoss(rules, StreetWay::Beg, 4) == 6);
    CHECK(mm6r::rules::reputationLoss(rules, StreetWay::Threat, 0) == 50);
    CHECK(mm6r::rules::reputationLoss(rules, StreetWay::Bribe, 30) == 0);
    const std::vector<std::uint32_t> bardAndPirate{36, 45};
    CHECK(mm6r::rules::partyReputation(rules, 100, bardAndPirate) == 100);
    CHECK(mm6r::rules::reputationWordRow(rules, 1000) == 510);
    CHECK(mm6r::rules::reputationWordRow(rules, 0) == 515);
    CHECK(mm6r::rules::reputationWordRow(rules, -1) == 516);
    CHECK(mm6r::rules::reputationWordRow(rules, -300) == 517);
    CHECK(mm6r::rules::reputationWordRow(rules, -5000) == 520);
}

TEST_CASE("greetingWords fills the fields of npcBTB.txt, read from the exe") {
    const auto rules = streetRules();
    mm6r::rules::GreetingFields fields;
    fields.name = "Ann";
    fields.sex = 1;
    fields.character = "Zoltan";
    fields.characterSex = 0;
    fields.bribe = 75;
    fields.hour = 8;
    fields.text = [](int row) { return "<" + std::to_string(row) + ">"; };
    CHECK(mm6r::rules::greetingWords(rules, "Good %05 %06 %02, I'm %01; %03 %14; %04 gold, 100%", fields) ==
          "Good <395> <385> Zoltan, I'm Ann; <384> <391>; 75 gold, 100%");
    fields.hour = 21;
    fields.characterSex = 1;
    CHECK(mm6r::rules::greetingWords(rules, "%05 %07 %10", fields) == "<397> <389> <389>");
}

TEST_CASE("likeNameIndex: a name starting as the character's, with the exe's quirks") {
    const std::vector<std::string> names{"Zed", "Bob", "Ann", "Bill", "Ben", "Carl"};
    std::mt19937 random(3);
    for (int i = 0; i < 20; ++i) {
        const auto index = mm6r::rules::likeNameIndex(names, 'b', random);
        CHECK((index >= 1 && index <= 3)); // from the first B to before the last (the list is sorted)
    }
}
