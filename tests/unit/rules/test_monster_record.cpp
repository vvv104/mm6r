#include "mm6r/rules/monster_record.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

using mm6r::data::MonsterKind;
using mm6r::rules::kindOfRecord;
using mm6r::rules::MonsterRecordRules;
using mm6r::rules::parseMonsterRecordRules;
using mm6r::rules::writeKindRecord;

namespace {

MonsterRecordRules rules() {
    const auto parsed = parseMonsterRecordRules(R"({"monsterRecord": {
        "attackKinds": ["Hit", "Spark", "Burn"], "firstMissiles": ["0", "DART", "FLAME"],
        "secondMissiles": ["0", "DART", "TORCH"], "bonuses": ["0", "itch", "nap"],
        "moves": ["Near", "Far"], "ais": ["Bold", "Shy"], "preferences": "xyz",
        "firstItemKind": 20, "itemKinds": ["HAT", "SHOE"]}})",
                                                "test");
    REQUIRE(parsed.ok());
    return parsed.value();
}

const std::map<std::string, int, std::less<>>& spells() {
    static const std::map<std::string, int, std::less<>> words{{"GUST", 7}, {"MIST", 9}};
    return words;
}

// A record whose bytes from 0x34 on are `bytes`.
std::vector<std::byte> record(const std::vector<int>& bytes) {
    constexpr std::size_t kSize = 548;
    constexpr std::size_t kFrom = 0x34;
    std::vector<std::byte> out(kSize);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        out[kFrom + i] = static_cast<std::byte>(bytes[i]);
    }
    return out;
}

MonsterKind table() {
    MonsterKind kind;
    kind.number = 5;
    kind.name = "Toad";
    kind.level = 3;
    kind.hitPoints = 12;
    kind.experience = 90;
    kind.speed = 200;
    kind.recovery = 80;
    kind.hostility = 2;
    kind.spell = "Mist,N,1";
    return kind;
}

} // namespace

TEST_CASE("kindOfRecord reads a named monster's own numbers, the rest from its kind") {
    const std::vector<int> bytes{
        5,    30, 25,   4,  10, 3,  21,   // kind, level, treasure: chance, gold, item level and kind
        1,    1,  0,    4,  5,            // flies, move, ai, hostility, preference
        2,    3,                          // bonus and its times
        2,    4,  6,    1,  2,            // first attack: type, dice, missile
        40,   2,  1,    8,  2,  2,        // second: chance, type, dice, missile
        15,   7,  0x8E,                   // spell: chance, which, master of 14
        10,   20, 200,  40, 50, 60,       // resistances
        3,    0,  111,  0,  0,  0,        // targets, quest item
        0x2C, 1,  0,    0,  35, 0,  0,  0 // full hit points, armor class
    };
    const auto kind = kindOfRecord(rules(), spells(), record(bytes), table());
    CHECK(kind.name == "Toad");
    CHECK(kind.level == 30);
    CHECK(kind.treasure.chance == 25);
    CHECK(kind.treasure.gold.count == 4);
    CHECK(kind.treasure.gold.sides == 10);
    CHECK(kind.treasure.itemLevel == 3);
    CHECK(kind.treasure.itemKind == "SHOE");
    CHECK(kind.flies);
    CHECK(kind.move == "Far");
    CHECK(kind.ai == "Bold");
    CHECK(kind.preference == "xz3"); // the bits 1 and 4, three at once
    CHECK(kind.bonus == "nap");
    CHECK(kind.bonusTimes == 3);
    CHECK(kind.attack.type == "Burn");
    CHECK(kind.attack.damage.count == 4);
    CHECK(kind.attack.damage.sides == 6);
    CHECK(kind.attack.damage.bonus == 1);
    CHECK(kind.attack.missile == "FLAME");
    CHECK(kind.secondAttackPercent == 40);
    CHECK(kind.secondAttack.type == "Burn");
    CHECK(kind.secondAttack.damage.count == 1);
    CHECK(kind.secondAttack.damage.sides == 8);
    CHECK(kind.secondAttack.damage.bonus == 2);
    CHECK(kind.secondAttack.missile == "TORCH");
    CHECK(kind.spellPercent == 15);
    CHECK(kind.spell == "GUST");
    CHECK(kind.spellMastery == 'M');
    CHECK(kind.spellSkill == 14);
    CHECK(kind.resistances.at(0) == std::optional(10));
    CHECK(!kind.resistances.at(2).has_value()); // 200 is immune
    CHECK(kind.resistances.at(5) == std::optional(60));
    CHECK(kind.quest == 111);
    CHECK(kind.hitPoints == 300);
    CHECK(kind.armorClass == 35);
    // Of its kind, whatever the record says.
    CHECK(kind.experience == 90);
    CHECK(kind.speed == 200);
    CHECK(kind.recovery == 80);
    CHECK(kind.hostility == 2);
}

TEST_CASE("writeKindRecord writes the numbers kindOfRecord reads") {
    const std::vector<int> bytes{
        5,    30, 25,   4,  10,  3,  21,    // kind, level, treasure: chance, gold, item level and kind
        1,    1,  0,    2,  5,              // flies, move, ai, hostility, preference
        2,    3,                            // bonus and its times
        2,    4,  6,    1,  2,              // first attack: type, dice, missile
        40,   2,  1,    8,  2,   2,         // second: chance, type, dice, missile
        15,   7,  0x8E,                     // spell: chance, which, master of 14
        10,   20, 200,  40, 50,  60,        // resistances
        3,    0,  111,  0,  0,   0,         // targets, quest item
        0x2C, 1,  0,    0,  35,  0,  0,  0, // full hit points, armor class
        90,   0,  0,    0,  200, 0,  0,  0  // experience, speed
    };
    const auto whole = record(bytes);
    std::vector<std::byte> written(whole.size());
    writeKindRecord(rules(), spells(), kindOfRecord(rules(), spells(), whole, table()), written);
    CHECK(written == whole);

    // The words of MONSTERS.TXT in any letter case; what is not known is nothing.
    auto kind = table();
    kind.level = 3;
    kind.move = "FAR";
    kind.bonus = "Itch";
    kind.attack.type = "unheard of";
    writeKindRecord(rules(), spells(), kind, written);
    CHECK(written[0x3C] == std::byte{1});
    CHECK(written[0x40] == std::byte{1});
    CHECK(written[0x42] == std::byte{0});
    CHECK(written[0x4E] == std::byte{9});

    std::vector<std::byte> small(0x40);
    writeKindRecord(rules(), spells(), kind, small);
    CHECK(small == std::vector<std::byte>(0x40));
}

TEST_CASE("kindOfRecord keeps the kind of a record that holds no numbers, and casts none without a spell") {
    CHECK(kindOfRecord(rules(), spells(), record({5}), table()).hitPoints == 12);
    CHECK(kindOfRecord(rules(), spells(), record({}), table()).spell == "Mist,N,1");
    CHECK(kindOfRecord({}, spells(), record({5, 30}), table()).level == 3);
    const auto plain = kindOfRecord(rules(), spells(), record({5, 30}), table());
    CHECK(plain.level == 30);
    CHECK(plain.spell.empty());
    CHECK(plain.treasure.itemKind.empty());
    CHECK(plain.preference.empty());
}

TEST_CASE("parseMonsterRecordRules refuses a list that is missing or not of words") {
    CHECK(parseMonsterRecordRules("{}", "test").ok());
    CHECK(!parseMonsterRecordRules("[]", "test").ok());
    CHECK(!parseMonsterRecordRules(R"({"monsterRecord": 1})", "test").ok());
    CHECK(!parseMonsterRecordRules(R"({"monsterRecord": {"attackKinds": ["Hit"]}})", "test").ok());
}
