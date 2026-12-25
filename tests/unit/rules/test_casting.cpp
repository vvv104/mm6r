#include "mm6r/data/item_table.h"
#include "mm6r/data/spell_table.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/casting.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

using mm6r::rules::CastingRules;
using mm6r::rules::CastStart;
using mm6r::rules::Character;
using mm6r::rules::CharacterItem;
using mm6r::rules::CharacterRules;
using mm6r::rules::EquipmentSlot;
using mm6r::rules::GuildRules;
using mm6r::rules::Mastery;
using mm6r::rules::SpellPower;

namespace {

constexpr std::size_t kCursed = 0;
constexpr float kScale = 2.1333333F;

std::string mm6Text() {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

struct Mm6 {
    std::string text = mm6Text();
    CharacterRules characters = mm6r::rules::parseCharacterRules(text, "mm6.json").value();
    GuildRules guilds = mm6r::rules::parseShopRules(text, "mm6.json").value().guilds;
    CastingRules casting = mm6r::rules::parseCasting(text, "mm6.json", characters).value();
};

// A character with `level` of the skill `school` at `mastery`.
Character caster(const Mm6& mm6, const char* school, int level, Mastery mastery) {
    Character c;
    c.skills.resize(mm6.characters.skills.size());
    c.skills.at(static_cast<std::size_t>(mm6.characters.skillIndex(school))) = {.level = level,
                                                                                .mastery = mastery};
    return c;
}

void wear(Character& c, EquipmentSlot slot, CharacterItem item) {
    c.items.push_back(item);
    c.equipment.at(static_cast<std::size_t>(slot)) = static_cast<std::int32_t>(c.items.size());
}

mm6r::data::SpellTable spellTable() {
    const auto table =
        mm6r::data::TabTable::parse("\tFire Spells\r\n"
                                    "6\t6\tFireball\tFire\tFireball\t8\t8\t8\tBoom.\ta\tb\tc\r\n"
                                    "\tAir Spells\r\n"
                                    "13\t2\tStatic Charge\tElec\tStatic\t2\t1\t0\tZap.\ta\tb\tc\r\n"
                                    "\tLight Spells\r\n"
                                    "80\t3\tDispel Magic\tnone\tDispel\t30\t30\t30\tGone.\ta\tb\tc\r\n"
                                    "\tDark Spells\r\n"
                                    "90\t2\tToxic Cloud\tPoison\tToxic\t30\t30\t30\tIck.\ta\tb\tc\r\n",
                                    "Spells.txt");
    REQUIRE(table.ok());
    return mm6r::data::SpellTable::parse(table.value());
}

} // namespace

TEST_CASE("casting: the rules read from the exe") {
    const Mm6 mm6;
    const auto& r = mm6.casting;
    CHECK(r.schoolSpecials == std::vector<std::int32_t>{30, 26, 34, 29, 33, 32, 27, 31, 28});
    REQUIRE(r.artifacts.size() == 3);
    CHECK(r.artifacts[0].item == 414);
    CHECK(r.artifacts[0].slots == std::vector<std::size_t>{9});
    CHECK(r.artifacts[2].schools == std::vector<std::size_t>{7, 8});
    CHECK(r.hirelings.at(19) == 4);
    CHECK(r.failCondition == static_cast<int>(kCursed));
    CHECK(r.failPercent == 50);
    CHECK(r.failRecovery == 100);
    REQUIRE(r.recovery.size() == 99);
    CHECK(r.recovery[5] == std::array<int, 3>{110, 100, 90});      // Fireball
    CHECK(r.recovery[54] == std::array<int, 3>{1000, 1000, 1000}); // Resurrection
    CHECK(r.recoveryLess.at(88) == 5);
}

TEST_CASE("casting: Enchant Item refuses, breaks or gives a bonus as the exe") {
    const Mm6 mm6;
    REQUIRE(mm6.casting.enchanting.has_value());
    const auto& rules = *mm6.casting.enchanting;
    CHECK(rules.spell == 29);
    CHECK(mm6.casting.itemPicks.contains(29));
    mm6r::data::Item ring;
    ring.equipStat = "Ring";
    mm6r::data::Item sword;
    sword.equipStat = "Weapon";
    mm6r::data::StandardBonusTable standard;
    standard.bonuses.resize(3);
    standard.bonuses[0].chance.at(10) = 5; // rings: 5, 0, 15 of 20
    standard.bonuses[2].chance.at(10) = 15;
    standard.ranges.at(2) = {.minimum = 6, .maximum = 8};  // treasure level 3
    standard.ranges.at(3) = {.minimum = 9, .maximum = 12}; // 4
    mm6r::data::SpecialBonusTable special;
    special.bonuses.resize(3);
    special.bonuses[0].chance.at(0) = 10;
    special.bonuses[0].level = 'C'; // not for the spell
    special.bonuses[1].chance.at(0) = 4;
    special.bonuses[1].level = 'A';
    special.bonuses[2].chance.at(0) = 6;
    special.bonuses[2].level = 'B';
    // The rolls given in turn.
    std::vector<std::size_t> rolls;
    const mm6r::rules::Random random = [&rolls](std::size_t count) {
        const auto roll = rolls.empty() ? 0 : rolls.front();
        if (!rolls.empty()) {
            rolls.erase(rolls.begin());
        }
        return roll % count;
    };
    using Kind = mm6r::rules::Enchanted::Kind;
    const auto cast = [&](Mastery mastery, int level, mm6r::rules::CharacterItem& item,
                          const mm6r::data::Item& kind, int value, std::vector<std::size_t> given) {
        rolls = std::move(given);
        return mm6r::rules::enchant(rules, {.level = level, .mastery = mastery}, item, kind, value, standard,
                                    special, random)
            .kind;
    };
    // Novice, level 5: 50 in a hundred; a standard bonus, rolled 6 of 20:
    // the third; its strength 6 + 2.
    mm6r::rules::CharacterItem item{.number = 100};
    CHECK(cast(Mastery::Basic, 5, item, ring, 500, {49, 6, 2}) == Kind::Enchanted);
    CHECK(item.bonus == 3);
    CHECK(item.bonusStrength == 8);
    // A bonus already: refused, left.
    CHECK(cast(Mastery::Basic, 5, item, ring, 500, {0}) == Kind::Refused);
    // A miss breaks it.
    mm6r::rules::CharacterItem plain{.number = 100};
    CHECK(cast(Mastery::Basic, 5, plain, ring, 500, {50}) == Kind::Broken);
    CHECK((plain.flags & mm6r::rules::kBroken) != 0);
    CHECK(cast(Mastery::Basic, 5, plain, ring, 500, {0}) == Kind::Refused); // broken
    // Too cheap: broken whatever the roll.
    mm6r::rules::CharacterItem cheap{.number = 100};
    CHECK(cast(Mastery::Expert, 10, cheap, ring, 449, {0}) == Kind::TooCheap);
    CHECK((cheap.flags & mm6r::rules::kBroken) != 0);
    // Past the items it may enchant.
    mm6r::rules::CharacterItem late{.number = 135};
    CHECK(cast(Mastery::Master, 10, late, ring, 5000, {0}) == Kind::Refused);
    // A weapon: refused below Master; at Master a special bonus of A or B,
    // rolled 4 of 10 (+1: the fifth): the B one; worth 250 is enough.
    mm6r::rules::CharacterItem blade{.number = 10};
    CHECK(cast(Mastery::Expert, 10, blade, sword, 5000, {0}) == Kind::Refused);
    CHECK(cast(Mastery::Master, 10, blade, sword, 250, {0, 4}) == Kind::Enchanted);
    CHECK(blade.special == 3);
    CHECK(blade.bonus == 0);
    // Expert, not a weapon: a special one at 80 or more, else standard of
    // level 4.
    mm6r::rules::CharacterItem other{.number = 100};
    CHECK(cast(Mastery::Expert, 10, other, ring, 500, {0, 79, 0, 3}) == Kind::Enchanted);
    CHECK(other.bonus == 1);
    CHECK(other.bonusStrength == 12);
}

TEST_CASE("casting: Lloyd's Beacon's slots, how long a beacon lasts and where it is cast") {
    const Mm6 mm6;
    REQUIRE(mm6.casting.lloydsBeacon.has_value());
    const auto& beacon = *mm6.casting.lloydsBeacon;
    CHECK(beacon.spell == 33);
    using mm6r::rules::beaconSlots;
    using mm6r::rules::beaconTicks;
    CHECK(beaconSlots(beacon, Mastery::None) == 0);
    CHECK(beaconSlots(beacon, Mastery::Basic) == 1);
    CHECK(beaconSlots(beacon, Mastery::Expert) == 3);
    CHECK(beaconSlots(beacon, Mastery::Master) == 5);
    constexpr std::int64_t kPerMinute = 256;
    constexpr std::int64_t kHour = 60 * kPerMinute;
    CHECK(beaconTicks(beacon, Mastery::Basic, 1, kPerMinute) == kHour);
    CHECK(beaconTicks(beacon, Mastery::Expert, 2, kPerMinute) == 2 * 24 * kHour);
    CHECK(beaconTicks(beacon, Mastery::Master, 3, kPerMinute) == 3 * 7 * 24 * kHour);
    CHECK_FALSE(mm6r::rules::beaconAllowed(beacon, "hive.blv"));
    CHECK_FALSE(mm6r::rules::beaconAllowed(beacon, "ZARENA.BLV"));
    CHECK(mm6r::rules::beaconAllowed(beacon, "oute3.odm"));
    // The slot's time: the hours begun under a day, else the days begun.
    using mm6r::rules::beaconTimeLeft;
    CHECK(beaconTimeLeft(kHour - 1, kPerMinute).count == 1);
    CHECK_FALSE(beaconTimeLeft(kHour - 1, kPerMinute).days);
    CHECK(beaconTimeLeft(kHour, kPerMinute).count == 2);
    CHECK(beaconTimeLeft(23 * kHour - 1, kPerMinute).count == 23);
    CHECK(beaconTimeLeft(23 * kHour, kPerMinute).days);
    CHECK(beaconTimeLeft(24 * kHour - 1, kPerMinute).count == 1);
    CHECK(beaconTimeLeft(24 * kHour, kPerMinute).days);
    CHECK(beaconTimeLeft(24 * kHour, kPerMinute).count == 2);
    CHECK(beaconTimeLeft(3 * 24 * kHour + 5, kPerMinute).count == 4);
}

TEST_CASE("casting: Town Portal's towns, where it takes the party below Master and where it is cast") {
    const Mm6 mm6;
    REQUIRE(mm6.casting.townPortal.has_value());
    const auto& portal = *mm6.casting.townPortal;
    CHECK(portal.spell == 31);
    CHECK(portal.chance == 10);
    CHECK(portal.defaultTown == 15);
    CHECK(portal.titleText == 10);
    CHECK(portal.hintText == 35);
    REQUIRE(portal.towns.size() == 6);
    // The buttons' order: New Sorpigal, Mist, Silver Cove, Free Haven,
    // Blackshire, White Cap.
    CHECK(portal.towns[0].map == "oute3.odm");
    CHECK(portal.towns[0].at == std::array<int, 3>{-9705, -6858, 161});
    CHECK(portal.towns[0].yaw == 1536);
    CHECK(portal.towns[0].nameText == 546);
    CHECK(portal.towns[5].mapStats == 7);
    // Below Master: the last town, else New Sorpigal.
    CHECK(mm6r::rules::portalTown(portal, 10)->map == "outd1.odm");
    CHECK(mm6r::rules::portalTown(portal, 0)->map == "oute3.odm");
    CHECK(mm6r::rules::portalTown(portal, 3)->map == "oute3.odm");
    CHECK_FALSE(mm6r::rules::portalAllowed(Mastery::Basic, true));
    CHECK(mm6r::rules::portalAllowed(Mastery::Basic, false));
    CHECK(mm6r::rules::portalAllowed(Mastery::Expert, true));
    CHECK_FALSE(mm6r::rules::portalAllowed(Mastery::None, false));
}

TEST_CASE("casting: spells taught for checks, with their schools at Master") {
    const Mm6 mm6;
    Character c;
    c.skills.resize(mm6.characters.skills.size());
    const std::array spells{15, 92};
    mm6r::rules::teachForChecks(mm6.characters, mm6.guilds, c, spells);
    CHECK(c.spells.at(14) == 1);
    CHECK(c.spells.at(91) == 1);
    CHECK(c.spellPoints >= 100);
    const auto sparks = mm6r::rules::spellPower(mm6.casting, mm6.characters, mm6.guilds, c, 15, {});
    CHECK(sparks.mastery == Mastery::Master);
    CHECK(sparks.level >= 10);
    CHECK(mm6r::rules::spellPower(mm6.casting, mm6.characters, mm6.guilds, c, 92, {}).mastery ==
          Mastery::Master);
}

TEST_CASE("casting: the level is the skill's, raised by items, artifacts and hirelings") {
    const Mm6 mm6;
    auto c = caster(mm6, "fire", 7, Mastery::Expert);
    const auto power = [&](std::vector<std::uint32_t> professions = {}) {
        return mm6r::rules::spellPower(mm6.casting, mm6.characters, mm6.guilds, c, 6, professions);
    };
    CHECK(power().level == 7);
    CHECK(power().mastery == Mastery::Expert);
    // Another school's spell: no skill.
    CHECK(mm6r::rules::spellPower(mm6.casting, mm6.characters, mm6.guilds, c, 13, {}).mastery ==
          Mastery::None);
    // A staff "of Fire Magic": 7 + 3; broken it gives nothing.
    wear(c, EquipmentSlot::MainHand, {.number = 61, .special = 30});
    CHECK(power().level == 10);
    c.items.back().flags = mm6r::rules::kBroken;
    CHECK(power().level == 7);
    c.items.back().flags = 0;
    // The amulet of the elements on 10: 15; a ring slot does not count.
    wear(c, EquipmentSlot::Amulet, {.number = 414});
    CHECK(power().level == 15);
    // Hirelings add after: an apprentice and a spell master.
    CHECK(power({17, 19}).level == 21);
    CHECK(power({17, 19}).mastery == Mastery::Expert);
    // The ring of the Light and Dark schools is no help to Fire.
    auto d = caster(mm6, "fire", 4, Mastery::Basic);
    wear(d, EquipmentSlot::Ring1, {.number = 412});
    CHECK(mm6r::rules::spellPower(mm6.casting, mm6.characters, mm6.guilds, d, 6, {}).level == 4);
}

TEST_CASE("casting: the cost is Spells.txt's by mastery, nothing at the school's free hour") {
    const Mm6 mm6;
    const auto spells = spellTable();
    const auto cost = [&](int spell, Mastery mastery, int hour, int minute) {
        return mm6r::rules::spellCost(mm6.casting, mm6.guilds, spells, spell, mastery, hour, minute);
    };
    CHECK(cost(6, Mastery::Basic, 9, 30) == 8);
    CHECK(cost(13, Mastery::Expert, 9, 30) == 1);
    CHECK(cost(13, Mastery::Master, 9, 30) == 0);
    // Dark at midnight, Light at noon, the whole first minute.
    CHECK(cost(90, Mastery::Basic, 0, 0) == 0);
    CHECK(cost(90, Mastery::Basic, 0, 1) == 30);
    CHECK(cost(90, Mastery::Basic, 12, 0) == 30);
    CHECK(cost(80, Mastery::Basic, 12, 0) == 0);
    CHECK(cost(80, Mastery::Basic, 0, 0) == 30);
    CHECK(cost(42, Mastery::Basic, 9, 30) == 0); // not in the table
}

TEST_CASE("casting: the recovery by mastery, less by level for some spells") {
    const Mm6 mm6;
    using mm6r::rules::spellRecovery;
    CHECK(spellRecovery(mm6.casting, 6, {.level = 10, .mastery = Mastery::Basic}) == 110);
    CHECK(spellRecovery(mm6.casting, 6, {.level = 10, .mastery = Mastery::Master}) == 90);
    // Dispel Magic: 120 at Basic, less the level.
    CHECK(spellRecovery(mm6.casting, 80, {.level = 10, .mastery = Mastery::Basic}) == 110);
    // Divine Intervention: 300 less 5 × the level, to 0 at least.
    CHECK(spellRecovery(mm6.casting, 88, {.level = 20, .mastery = Mastery::Master}) == 200);
    CHECK(spellRecovery(mm6.casting, 88, {.level = 70, .mastery = Mastery::Master}) == 0);
    // First Aid: 80 at any level; it is its target's that it shortens.
    CHECK(spellRecovery(mm6.casting, 68, {.level = 10, .mastery = Mastery::Expert}) == 80);
}

TEST_CASE(
    "casting: Dark Containment darkens the night outdoors, strikes all seen, a curse on each (the user's "
    "design)") {
    const Mm6 mm6;
    const auto& c = mm6.casting;
    REQUIRE(c.darknesses.contains(99));
    const auto& dark = c.darknesses.at(99);
    CHECK(dark.in == doctest::Approx(1.0f));
    CHECK(dark.hold == doctest::Approx(0.5f));
    CHECK(dark.out == doctest::Approx(1.0f));
    CHECK(dark.curses == std::vector<std::string>{"curse", "shrink", "fear", "stone", "paralyze", "slow",
                                                  "feeblemind", "charm", "stun"});
    CHECK(c.stuns.contains(dark.stunAs));
    CHECK(dark.ticks == 128);
    CHECK(dark.most == 30);
    CHECK(dark.power == std::array<int, 2>{2, 4});
    CHECK(dark.sound == "41rockblast02");
    CHECK(c.areas.at(99).seen == 4096);
    CHECK_FALSE(c.missiles.contains(99));
    CHECK_FALSE(c.targetPicks.contains(99));
    CHECK(c.outdoorsOnly.contains(99));
    // 50 + 1-50 a level: at level 2, rolls of 0 and 49 are 1 and 50.
    std::vector<std::size_t> rolls{0, 49};
    std::size_t next = 0;
    const mm6r::rules::Random random = [&](std::size_t count) { return rolls.at(next++) % count; };
    CHECK(mm6r::rules::spellDamage(c, 99, 2, 100, random) == 101);
}

TEST_CASE(
    "casting: First Aid takes the caster's level in ticks off its target's recovery, at its items' rate") {
    const Mm6 mm6;
    using mm6r::rules::hastenRecovery;
    Character target;
    target.recovery = 100;
    hastenRecovery(mm6.casting, 68, {.level = 12, .mastery = Mastery::Master}, target, 100);
    CHECK(target.recovery == 88);
    // Half as much again with an item of Recovery on (read from the exe).
    hastenRecovery(mm6.casting, 68, {.level = 12, .mastery = Mastery::Master}, target, 150);
    CHECK(target.recovery == 70);
    hastenRecovery(mm6.casting, 68, {.level = 100, .mastery = Mastery::Master}, target, 100);
    CHECK(target.recovery == 0);
    // Other spells leave it.
    target.recovery = 50;
    hastenRecovery(mm6.casting, 47, {.level = 12, .mastery = Mastery::Master}, target, 100);
    CHECK(target.recovery == 50);
}

TEST_CASE(
    "casting: a wand casts at level 8 and Basic for a charge, a scroll at level 5 and Master, as the exe") {
    const Mm6 mm6;
    const auto table =
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t1\tWeapon\tSword\t3d3\t2\r\n"
                                    "2\tb\tRod\t1\tWeaponW\tMisc\tS13\t50\r\n"
                                    "3\tc\tSheet\t1\tSscroll\tMisc\tS6\t1\r\n"
                                    "4\td\tTome\t1\tBook\tMisc\tS6\t1\r\n"
                                    "153\te\tStick\t1\tWeaponW\tMisc\tS81\t25\r\n",
                                    "ITEMS.TXT");
    REQUIRE(table.ok());
    const auto items = mm6r::data::ItemTable::parse(table.value());
    const auto cast = [&](int number) { return mm6r::rules::itemCast(mm6.casting, *items.find(number)); };
    CHECK_FALSE(cast(1));
    CHECK_FALSE(cast(4)); // a book teaches
    REQUIRE(cast(2));
    CHECK(cast(2)->spell == 13);
    CHECK(cast(2)->power.level == 8);
    CHECK(cast(2)->power.mastery == Mastery::Basic);
    CHECK_FALSE(cast(2)->scroll);
    REQUIRE(cast(3));
    CHECK(cast(3)->spell == 6);
    CHECK(cast(3)->power.level == 5);
    CHECK(cast(3)->power.mastery == Mastery::Master);
    CHECK(cast(3)->scroll);
    CHECK(cast(153)->spell == 86); // what its name says, not its Mod1

    Character c;
    CHECK_FALSE(mm6r::rules::wandCast(mm6.casting, items, c));
    CharacterItem wand;
    wand.number = 2;
    wand.charges = 2;
    wear(c, EquipmentSlot::MainHand, wand);
    REQUIRE(mm6r::rules::wandCast(mm6.casting, items, c));
    c.items[0].flags |= mm6r::rules::kBroken;
    CHECK_FALSE(mm6r::rules::wandCast(mm6.casting, items, c));
    c.items[0].flags = 0;
    mm6r::rules::spendCharge(items, c);
    CHECK(c.items[0].charges == 1);
    mm6r::rules::spendCharge(items, c); // the last: it is gone
    CHECK(c.items[0].number == 0);
    CHECK(c.equipped(EquipmentSlot::MainHand) == nullptr);
    mm6r::rules::spendCharge(items, c);
    // A sword is no wand.
    Character swordsman;
    wear(swordsman, EquipmentSlot::MainHand, {.number = 1});
    mm6r::rules::spendCharge(items, swordsman);
    CHECK(swordsman.items[0].number == 1);
}

TEST_CASE("casting: too few points, or a curse, stop a cast") {
    const Mm6 mm6;
    Character c;
    c.spellPoints = 5;
    const mm6r::rules::Random never = [](std::size_t) -> std::size_t { return 99; };
    const mm6r::rules::Random always = [](std::size_t) -> std::size_t { return 0; };
    CHECK(mm6r::rules::startCast(mm6.casting, c, 8, kScale, always) == CastStart::NoPoints);
    CHECK(c.spellPoints == 5);
    CHECK(mm6r::rules::startCast(mm6.casting, c, 4, kScale, always) == CastStart::Ready);
    CHECK(c.spellPoints == 5); // spent by the spell, not here
    c.conditions.at(kCursed) = 100;
    CHECK(mm6r::rules::startCast(mm6.casting, c, 4, kScale, never) == CastStart::Ready);
    CHECK(mm6r::rules::startCast(mm6.casting, c, 4, kScale, always) == CastStart::Failed);
    CHECK(c.spellPoints == 1);
    CHECK(c.recovery == 213);
    // A longer recovery stays.
    c.spellPoints = 5;
    c.recovery = 500;
    CHECK(mm6r::rules::startCast(mm6.casting, c, 4, kScale, always) == CastStart::Failed);
    CHECK(c.recovery == 500);
}

TEST_CASE("casting: only the spells that hurt monsters may be the attack spell") {
    const Mm6 mm6;
    CHECK(mm6r::rules::damaging(mm6.casting, 6));        // Fireball
    CHECK(mm6r::rules::damaging(mm6.casting, 7));        // Ring of Fire
    CHECK_FALSE(mm6r::rules::damaging(mm6.casting, 34)); // Stun
    CHECK_FALSE(mm6r::rules::damaging(mm6.casting, 81)); // Slow
    CHECK_FALSE(mm6r::rules::damaging(mm6.casting, 47)); // Healing Touch
    CHECK_FALSE(mm6r::rules::damaging(mm6.casting, 21)); // Fly
}

TEST_CASE("casting: a click casts the quick spells cast at a target (the exe's Ctrl)") {
    const Mm6 mm6;
    CHECK(mm6r::rules::castAtClick(mm6.casting, 6));        // Fireball
    CHECK(mm6r::rules::castAtClick(mm6.casting, 34));       // Stun
    CHECK(mm6r::rules::castAtClick(mm6.casting, 81));       // Slow
    CHECK_FALSE(mm6r::rules::castAtClick(mm6.casting, 47)); // Healing Touch
    CHECK_FALSE(mm6r::rules::castAtClick(mm6.casting, 21)); // Fly
    CHECK_FALSE(mm6r::rules::castAtClick(mm6.casting, 0));  // none
}

TEST_CASE("casting: a spell's object is its school's and place's") {
    const Mm6 mm6;
    CHECK(mm6r::rules::spellObject(mm6.casting, mm6.guilds, 1) == 1000);  // Torch Light
    CHECK(mm6r::rules::spellObject(mm6.casting, mm6.guilds, 6) == 1050);  // Fireball
    CHECK(mm6r::rules::spellObject(mm6.casting, mm6.guilds, 18) == 2060); // Lightning Bolt
    CHECK(mm6r::rules::spellObject(mm6.casting, mm6.guilds, 99) == 9100); // Dark Containment
    CHECK(mm6r::rules::spellObject(mm6.casting, mm6.guilds, 0) == 0);
    CHECK(mm6r::rules::spellObject(mm6.casting, mm6.guilds, 100) == 0);
}

TEST_CASE("casting: the damage of a spell by its level, rolled as the exe") {
    const Mm6 mm6;
    // Every die rolls its least, or its most.
    const mm6r::rules::Random least = [](std::size_t) -> std::size_t { return 0; };
    const mm6r::rules::Random most = [](std::size_t count) -> std::size_t { return count - 1; };
    const auto damage = [&](int spell, int level, const mm6r::rules::Random& random, int hitPoints = 0) {
        return mm6r::rules::spellDamage(mm6.casting, spell, level, hitPoints, random);
    };
    CHECK(damage(4, 10, least) == 10); // Fire Bolt: 10d4
    CHECK(damage(4, 10, most) == 40);
    CHECK(damage(2, 10, most) == 8);   // Flame Arrow: 1d8, whatever the level
    CHECK(damage(7, 10, least) == 16); // Ring of Fire: the level + 6
    CHECK(damage(8, 5, most) == 19);   // Fire Blast: 5d3 + 4
    CHECK(damage(13, 10, least) == 2); // Static Charge: 2 to 6
    CHECK(damage(13, 10, most) == 6);
    CHECK(damage(24, 10, most) == 6); // Cold Beam: 2d3
    // Acid Burst: 9 + 1 to 9 a level (its description; the exe's 0 to 8).
    CHECK(damage(30, 4, least) == 9 + 4);
    CHECK(damage(30, 4, most) == 9 + 36);
    // Mass Distortion: (2 × the level + 25) % of the monster's hit points.
    CHECK(damage(44, 10, least, 200) == 90);
    CHECK(damage(34, 10, most) == 0); // Stun hurts nothing
    CHECK(damage(4, 0, most) == 0);
}

TEST_CASE("casting: a monster resists a spell by its kind") {
    const Mm6 mm6;
    using mm6r::rules::spellResistance;
    CHECK(spellResistance(mm6.casting, 6, "Fire") == 0);
    CHECK(spellResistance(mm6.casting, 18, "Elec") == 1);
    CHECK(spellResistance(mm6.casting, 28, "COLD") == 2);
    CHECK(spellResistance(mm6.casting, 90, "Pois") == 3);
    CHECK(spellResistance(mm6.casting, 35, "Magic") == 5);
    CHECK(spellResistance(mm6.casting, 41, "Phys") == 4);
    CHECK(spellResistance(mm6.casting, 1, "none") == 4);
    CHECK_FALSE(spellResistance(mm6.casting, 82, "Magic").has_value()); // Destroy Undead
}

TEST_CASE("casting: a spell's sound, and the height its missile leaves at") {
    const Mm6 mm6;
    CHECK(mm6r::rules::spellSound(mm6.casting, mm6.guilds, 1) == 10000);
    CHECK(mm6r::rules::spellSound(mm6.casting, mm6.guilds, 6) == 10050);
    CHECK(mm6r::rules::spellSound(mm6.casting, mm6.guilds, 99) == 18100);
    CHECK(mm6r::rules::spellSound(mm6.casting, mm6.guilds, 0) == 0);
    CHECK(mm6r::rules::missileHeight(mm6.casting, 6) == doctest::Approx(1.0F / 3.0F));
    CHECK(mm6r::rules::missileHeight(mm6.casting, 30) == doctest::Approx(0.5F)); // Acid Burst
    CHECK(mm6.casting.missiles.contains(6));
    CHECK_FALSE(mm6.casting.missiles.contains(7)); // Ring of Fire strikes around
}

TEST_CASE("casting: the fans of missiles, as many as the mastery gives") {
    const Mm6 mm6;
    using mm6r::rules::Mastery;
    CHECK(mm6r::rules::fanCount(mm6.casting, 8, Mastery::Basic) == 3); // Fire Blast
    CHECK(mm6r::rules::fanCount(mm6.casting, 8, Mastery::Master) == 7);
    CHECK(mm6r::rules::fanCount(mm6.casting, 26, Mastery::Basic) == 1); // Poison Spray
    CHECK(mm6r::rules::fanCount(mm6.casting, 26, Mastery::Expert) == 3);
    CHECK(mm6r::rules::fanCount(mm6.casting, 6, Mastery::Master) == 0); // Fireball: one
    CHECK(mm6r::rules::fanCount(mm6.casting, 8, Mastery::None) == 0);
    CHECK(mm6.casting.fanArc == doctest::Approx(60.0F));
    CHECK_FALSE(mm6.casting.fans.at(8).targetPitch); // as the party looks
    CHECK(mm6.casting.fans.at(15).targetPitch);
}

TEST_CASE("casting: the strikes on an area, and where spells may be cast") {
    const Mm6 mm6;
    using mm6r::rules::Mastery;
    CHECK(mm6r::rules::areaRadius(mm6.casting, 7, Mastery::Basic) == 512); // Ring of Fire
    CHECK(mm6r::rules::areaRadius(mm6.casting, 7, Mastery::Expert) == 1024);
    CHECK(mm6r::rules::areaRadius(mm6.casting, 7, Mastery::None) == 0);
    CHECK(mm6r::rules::areaRadius(mm6.casting, 10, Mastery::Master) == 0); // Inferno: those seen
    CHECK(mm6.casting.areas.at(10).seen == 4096);
    CHECK(mm6.casting.areas.at(84).seen == 4096); // Prismatic Light
    CHECK(mm6.casting.indoorsOnly.at(10) == 492);
    CHECK(mm6.casting.outdoorsOnly.at(9) == 491); // Meteor Shower
    CHECK_FALSE(mm6.casting.indoorsOnly.contains(7));
    CHECK(mm6.casting.outdoorsOnly.at(43) == 428);      // Death Blossom: "Spell failed"
    CHECK(mm6.casting.outdoorsOnly.at(21) == 494);      // Fly
    CHECK_FALSE(mm6.casting.outdoorsOnly.contains(27)); // Water Walk: only useful outdoors
}

TEST_CASE("casting: the sparks over the faces of a spell cast, as the exe") {
    const Mm6 mm6;
    CHECK(mm6.casting.sparks.at(3) == "over01");  // Torch Light
    CHECK(mm6.casting.sparks.at(23) == "over02"); // on the one it is cast on
    CHECK(mm6.casting.sparks.at(85) == "over03");
    CHECK(mm6.casting.sparks.at(94) == "over01"); // the overlay not in the data: its first
    CHECK_FALSE(mm6.casting.sparks.contains(50)); // none
    CHECK_FALSE(mm6.casting.sparks.contains(6));  // Fireball
}

TEST_CASE("casting: the showers, the lobbed spell and the bursts on an area") {
    const Mm6 mm6;
    using mm6r::rules::Mastery;
    CHECK(mm6r::rules::showerCount(mm6.casting, 9, Mastery::Basic) == 8);    // Meteor Shower
    CHECK(mm6r::rules::showerCount(mm6.casting, 22, Mastery::Master) == 16); // Starburst
    CHECK(mm6r::rules::showerCount(mm6.casting, 6, Mastery::Master) == 0);
    CHECK(mm6.casting.showerAhead == doctest::Approx(2048.0F));
    CHECK(mm6.casting.showerRise == doctest::Approx(2500.0F));
    CHECK(mm6.casting.showerRiseRoll == 1000);
    CHECK(mm6.casting.showerSpread == 512);
    CHECK(mm6.casting.lobs.at(43) == doctest::Approx(45.0F));
    CHECK(mm6.casting.areaBursts.contains(9));
    CHECK(mm6.casting.areaBursts.contains(43));
    CHECK(mm6.casting.areaBursts.contains(6));  // Fireball, by its description
    CHECK(mm6.casting.areaBursts.contains(97)); // Dragon Breath
    CHECK(mm6.casting.burstRadius == doctest::Approx(512.0F));
    // Death Blossom's by mastery, larger at Expert, largest at Master (its
    // description; the exe's 512 at all, taken for Expert, the user's decision).
    using mm6r::rules::burstRadius;
    CHECK(burstRadius(mm6.casting, 43, Mastery::Basic) == doctest::Approx(256.0F));
    CHECK(burstRadius(mm6.casting, 43, Mastery::Expert) == doctest::Approx(512.0F));
    CHECK(burstRadius(mm6.casting, 43, Mastery::Master) == doctest::Approx(768.0F));
    CHECK(burstRadius(mm6.casting, 6, Mastery::Master) == doctest::Approx(512.0F));
    CHECK(burstRadius(mm6.casting, 2, Mastery::Master) == doctest::Approx(0.0F));
    CHECK(mm6.casting.burstSight == doctest::Approx(50.0F));
    CHECK(mm6.casting.burstPartyRadius == doctest::Approx(32.0F));
    CHECK(mm6r::rules::spellHarmKind(mm6.casting, "Fire") == 2);
    CHECK(mm6r::rules::spellHarmKind(mm6.casting, "Pois") == 5);
    CHECK(mm6r::rules::spellHarmKind(mm6.casting, "Phys") == 0);
}

TEST_CASE("casting: the heals, on a character picked or the party") {
    const Mm6 mm6;
    using mm6r::rules::Mastery;
    const mm6r::rules::Random high = [](std::size_t sides) { return sides - 1; };
    Character c;
    c.hitPoints = 1;
    CHECK(mm6r::rules::castOnPick(mm6.casting, 47, Mastery::Master));      // Healing Touch
    CHECK_FALSE(mm6r::rules::castOnPick(mm6.casting, 77, Mastery::Basic)); // Power Cure: all
    // Healing Touch at Expert: 2d3 + 3, at most the full hit points.
    CHECK(mm6r::rules::mend(mm6.casting, 47, {.level = 4, .mastery = Mastery::Expert}, c, 100, 0, 256, high));
    CHECK(c.hitPoints == 1 + 9);
    CHECK(mm6r::rules::mend(mm6.casting, 71, {.level = 50, .mastery = Mastery::Basic}, c, 100, 0, 256, high));
    CHECK(c.hitPoints == 100); // Cure Wounds 2L + 5, capped
    // The unconscious come to above 0; the dead are not healed.
    c.hitPoints = -5;
    c.conditions.at(13) = 7;
    CHECK(mm6r::rules::mend(mm6.casting, 68, {.level = 1, .mastery = Mastery::Master}, c, 100, 0, 256, high));
    CHECK(c.hitPoints == 5); // First Aid at Master: 10
    CHECK(c.conditions.at(13) == 0);
    c.conditions.at(14) = 7;
    CHECK_FALSE(
        mm6r::rules::mend(mm6.casting, 68, {.level = 1, .mastery = Mastery::Master}, c, 100, 0, 256, high));
    CHECK(c.hitPoints == 5);
    CHECK(mm6.casting.heals.at(77).party);
    CHECK(mm6.casting.pickText == 39);
    CHECK(mm6.casting.pickRecovery == 300);
}

TEST_CASE("casting: the cures, all within the same windows") {
    const Mm6 mm6;
    // 3 minutes, 3 hours and 3 days a level.
    CHECK(mm6.casting.cures.size() == 11);
    for (const auto& [spell, cure] : mm6.casting.cures) {
        CAPTURE(spell);
        CHECK(cure.window == std::array{180, 10800, 259200});
    }
    using mm6r::rules::Mastery;
    const mm6r::rules::Random any = [](std::size_t) { return 0; };
    constexpr std::int64_t kPerMinute = 256;
    Character c;
    // Cure Poison at Normal, level 2: 6 minutes.
    c.conditions.at(6) = 1000;
    CHECK_FALSE(mm6r::rules::mend(mm6.casting, 72, {.level = 2, .mastery = Mastery::Basic}, c, 50,
                                  1000 + (6 * kPerMinute), kPerMinute, any)); // not at the window itself
    CHECK(c.conditions.at(6) == 1000);
    CHECK(mm6r::rules::mend(mm6.casting, 72, {.level = 2, .mastery = Mastery::Basic}, c, 50,
                            1000 + (6 * kPerMinute) - 1, kPerMinute, any));
    CHECK(c.conditions.at(6) == 0);
    // Raise Dead at Expert, level 1: 3 hours; weak from then on, alive with a
    // hit point and awake.
    c.conditions.at(14) = 500;
    c.conditions.at(13) = 400;
    c.hitPoints = -80;
    const std::int64_t now = 500 + (179 * kPerMinute);
    CHECK(mm6r::rules::mend(mm6.casting, 53, {.level = 1, .mastery = Mastery::Expert}, c, 50, now, kPerMinute,
                            any));
    CHECK(c.conditions.at(14) == 0);
    CHECK(c.conditions.at(13) == 0);
    CHECK(c.hitPoints == 1);
    CHECK(c.conditions.at(1) == now);
    // Shared Life at Master, level 2: 6 more shared among those who can act.
    std::array party{Character{}, Character{}, Character{}};
    party[0].hitPoints = 10;
    party[1].hitPoints = 2;
    party[2].hitPoints = -20;
    const std::array full{100, 100, 100};
    const std::array<std::uint8_t, 3> able{1, 1, 0};
    mm6r::rules::shareLife(mm6.casting, 54, {.level = 2, .mastery = Mastery::Master}, party, full, able);
    CHECK(party[0].hitPoints == 9);
    CHECK(party[1].hitPoints == 9);
    CHECK(party[2].hitPoints == -20);
}

TEST_CASE("casting: all the spells are those of the schools") {
    const Mm6 mm6;
    const auto spells = mm6r::rules::allSpells(mm6.guilds);
    REQUIRE_FALSE(spells.empty());
    CHECK(spells.front() == 1);
    CHECK(spells.size() == mm6.guilds.schools.size() * static_cast<std::size_t>(mm6.guilds.spellsPerSchool));
    CHECK(spells.back() == static_cast<int>(spells.size()));
}

TEST_CASE("casting: no spells taught for checks change nothing") {
    const Mm6 mm6;
    Character c;
    mm6r::rules::teachForChecks(mm6.characters, mm6.guilds, c, {});
    CHECK(c.spellPoints == 0);
    CHECK(c.skills.empty());
}

TEST_CASE("enchant: the spells on a character picked or all, and on the party, for their time") {
    const Mm6 mm6;
    const auto& buffs = mm6.characters.buffs;
    constexpr std::int64_t kPerMinute = 256;
    const std::int64_t now = 100000;
    std::array<Character, 4> party{};
    mm6r::rules::Buffs partyBuffs{};
    // Bless at Normal waits for a pick, at Expert falls on all.
    CHECK(mm6r::rules::castOnPick(mm6.casting, 46, Mastery::Basic));
    CHECK_FALSE(mm6r::rules::castOnPick(mm6.casting, 46, Mastery::Expert));
    // Lucky Day below Master, the party's spells never.
    CHECK(mm6r::rules::castOnPick(mm6.casting, 48, Mastery::Expert));
    CHECK_FALSE(mm6r::rules::castOnPick(mm6.casting, 48, Mastery::Master));
    CHECK_FALSE(mm6r::rules::castOnPick(mm6.casting, 3, Mastery::Basic));

    const auto bless = buffs.slot("attack").value();
    REQUIRE(mm6r::rules::enchant(mm6.casting, 46, {.level = 4, .mastery = Mastery::Basic}, 2, party, 1,
                                 partyBuffs, now, kPerMinute));
    CHECK_FALSE(party[0].buffs.at(bless).active());
    const auto& on = party[1].buffs.at(bless);
    CHECK(on.power == 5 + 4);
    CHECK(on.mastery == 1);
    CHECK(on.caster == 3);
    // An hour and five minutes a level (its description).
    CHECK(on.expires == now + ((60 + (5 * 4)) * kPerMinute));
    REQUIRE(mm6r::rules::enchant(mm6.casting, 46, {.level = 4, .mastery = Mastery::Master}, 0, party,
                                 std::nullopt, partyBuffs, now, kPerMinute));
    for (const auto& one : party) {
        CHECK(one.buffs.at(bless).expires == now + ((60 + (15 * 4)) * kPerMinute));
    }

    // Haste passes the weak by.
    party[2].conditions.at(mm6.casting.weak) = 50;
    REQUIRE(mm6r::rules::enchant(mm6.casting, 5, {.level = 2, .mastery = Mastery::Expert}, 0, party,
                                 std::nullopt, partyBuffs, now, kPerMinute));
    const auto haste = buffs.slot("haste").value();
    CHECK(party[0].buffs.at(haste).active());
    CHECK_FALSE(party[2].buffs.at(haste).active());

    // Protection from Fire on the party: 2 a level at Expert, an hour a level.
    REQUIRE(mm6r::rules::enchant(mm6.casting, 3, {.level = 5, .mastery = Mastery::Expert}, 0, party,
                                 std::nullopt, partyBuffs, now, kPerMinute));
    const auto& fire = partyBuffs.at(buffs.slot("fire", true).value());
    CHECK(fire.power == 10);
    CHECK(fire.expires == now + (5 * 60 * kPerMinute));

    // Day of the Gods: Power and the rest on all at the caster's mastery,
    // the level × 2, 3, 4 in place of a power a level that grows with the
    // mastery, each lasting as at the level × 2, 3, 4: at Master level 3,
    // 10 + 4 a level for 12 hours; Guardian Angel with them (its description).
    partyBuffs.at(buffs.slot("guardianAngel", true).value()) = {};
    REQUIRE(mm6r::rules::enchant(mm6.casting, 83, {.level = 3, .mastery = Mastery::Master}, 0, party,
                                 std::nullopt, partyBuffs, now, kPerMinute));
    for (const auto& one : party) {
        const auto& might = one.buffs.at(buffs.slot("might").value());
        CHECK(might.power == 10 + (4 * 3));
        CHECK(might.expires == now + (4 * 3 * 60 * kPerMinute));
        CHECK(one.buffs.at(buffs.slot("luck").value()).power == 10 + (4 * 3));
    }
    CHECK(partyBuffs.at(buffs.slot("guardianAngel", true).value()).expires ==
          now + (4 * 3 * 60 * kPerMinute));
    // Day of Protection alike: at Expert level 5, 3 a level, the protections
    // and Wizard Eye for 15 hours, Feather Fall 10 minutes × 15.
    REQUIRE(mm6r::rules::enchant(mm6.casting, 94, {.level = 5, .mastery = Mastery::Expert}, 0, party,
                                 std::nullopt, partyBuffs, now, kPerMinute));
    for (const auto* slot : {"fire", "magic"}) {
        const auto& put = partyBuffs.at(buffs.slot(slot, true).value());
        CHECK(put.expires == now + (3 * 5 * 60 * kPerMinute));
        CHECK(put.power == 3 * 5);
    }
    CHECK(partyBuffs.at(buffs.slot("wizardEye", true).value()).expires == now + (3 * 5 * 60 * kPerMinute));
    CHECK(partyBuffs.at(buffs.slot("featherFall", true).value()).expires == now + (3 * 5 * 10 * kPerMinute));
    // Hour of Power alike: a power that does not grow with the mastery stays,
    // the level + 5; at Master level 4 for an hour + 15 minutes × 16, Haste
    // an hour + 3 minutes × 16.
    REQUIRE(mm6r::rules::enchant(mm6.casting, 85, {.level = 4, .mastery = Mastery::Master}, 0, party,
                                 std::nullopt, partyBuffs, now, kPerMinute));
    CHECK(party[0].buffs.at(bless).power == 4 + 5);
    CHECK(party[0].buffs.at(bless).expires == now + ((60 + (15 * 4 * 4)) * kPerMinute));
    CHECK(party[0].buffs.at(haste).expires == now + ((60 + (3 * 4 * 4)) * kPerMinute));

    // Fly and Water Walk on the party: 5 minutes, 10 minutes, an hour a level (their descriptions).
    for (const auto& [spell, slot] : {std::pair{21, "fly"}, std::pair{27, "waterWalk"}}) {
        REQUIRE(mm6r::rules::enchant(mm6.casting, spell, {.level = 3, .mastery = Mastery::Expert}, 1, party,
                                     std::nullopt, partyBuffs, now, kPerMinute));
        const auto& put = partyBuffs.at(buffs.slot(slot, true).value());
        CHECK(put.expires == now + (3 * 10 * kPerMinute));
        CHECK(put.caster == 2);
    }
    REQUIRE(mm6r::rules::enchant(mm6.casting, 21, {.level = 2, .mastery = Mastery::Master}, 0, party,
                                 std::nullopt, partyBuffs, now, kPerMinute));
    CHECK(partyBuffs.at(buffs.slot("fly", true).value()).expires == now + (2 * 60 * kPerMinute));
    // Each takes a spell point of its caster while used: Fly every 5 minutes,
    // Water Walk 20 (their descriptions).
    CHECK(buffs.drainMinutes.at("fly") == 5);
    CHECK(buffs.drainMinutes.at("waterWalk") == 5);
    // Wizard Eye shows what lies and flies from Expert, the events from
    // Master (its description, read from the exe).
    CHECK(buffs.wizardEyeObjects == 2);
    CHECK(buffs.wizardEyeEvents == 3);

    CHECK_FALSE(mm6r::rules::enchant(mm6.casting, 2, {.level = 3, .mastery = Mastery::Basic}, 0, party,
                                     std::nullopt, partyBuffs, now, kPerMinute));
}

TEST_CASE("casting: Jump throws the party up from the ground only (read from the exe)") {
    const Mm6 mm6;
    CHECK(mm6.casting.jumps.at(19) == doctest::Approx(1000.0f));
    CHECK(mm6.casting.groundOnly.at(19) == 493);
    // Refused in the air, Jump costs the cast's recovery still; so does Fly
    // indoors; Water Walk indoors not (found in the exe).
    CHECK(mm6.casting.refusedRecovers.contains(19));
    CHECK(mm6.casting.refusedRecovers.contains(21));
    CHECK_FALSE(mm6.casting.refusedRecovers.contains(22));
}

TEST_CASE("casting: Sun Ray only outdoors by day, from 5:00 to 21:00 (read from the exe)") {
    const Mm6 mm6;
    CHECK(mm6.casting.missiles.contains(87));
    CHECK(mm6.casting.outdoorsOnly.at(87) == 428);
    CHECK_FALSE(mm6r::rules::castAtHour(mm6.casting, 87, 4));
    CHECK(mm6r::rules::castAtHour(mm6.casting, 87, 5));
    CHECK(mm6r::rules::castAtHour(mm6.casting, 87, 20));
    CHECK_FALSE(mm6r::rules::castAtHour(mm6.casting, 87, 21));
    CHECK(mm6r::rules::castAtHour(mm6.casting, 2, 0)); // no hours
    mm6r::rules::CastingRules night;
    night.hours[96] = {{.from = 21, .to = 5, .text = 428}};
    CHECK(mm6r::rules::castAtHour(night, 96, 23));
    CHECK(mm6r::rules::castAtHour(night, 96, 4));
    CHECK_FALSE(mm6r::rules::castAtHour(night, 96, 12));
}

TEST_CASE("casting: the spells laid on monsters, Finger of Death and Stun (read from the exe)") {
    const Mm6 mm6;
    const auto& stone = mm6.casting.hexes.at(42);
    CHECK(stone.spell == "stone");
    CHECK(stone.seconds == std::array{300, 600, 1200});
    CHECK_FALSE(stone.mass);
    CHECK(mm6.casting.hexes.at(93).power == std::array{2, 3, 4});
    const auto& turn = mm6.casting.hexes.at(52);
    CHECK(turn.mass);
    CHECK_FALSE(turn.resisted);
    CHECK(turn.undead == 1);
    CHECK(turn.plus == 180); // the description's 3 minutes (the exe's 3 seconds a slip)
    CHECK(mm6.casting.hexes.at(62).undead == -1);
    CHECK(mm6.casting.hexes.at(91).seconds == std::array{120, 180, 240});
    CHECK(mm6.casting.slays.at(95) == std::array{3, 4, 5});
    CHECK(mm6.casting.stuns.at(34).perLevel == std::array{2, 4, 4});
    CHECK(mm6.casting.stuns.at(34).plus == 10);
    CHECK(mm6.casting.stuns.at(34).push == doctest::Approx(500.0f));
    CHECK(mm6.casting.massSight == doctest::Approx(4096.0f));
    for (const int missile : {34, 42, 61, 63, 81, 86, 93, 95}) {
        CHECK(mm6.casting.missiles.contains(missile));
    }
}

TEST_CASE(
    "casting: Dispel Magic and Reanimate (read from the exe; Reanimate's hit points its description's)") {
    const Mm6 mm6;
    CHECK(mm6.casting.dispels.contains(80));
    CHECK(mm6.casting.reanimates.at(89).perLevel == std::array{10, 20, 30});
    CHECK(mm6.casting.reanimates.at(89).noneText == 496);
}

TEST_CASE("casting: Moon Ray and Armageddon, cast so many times a day (read from the exe)") {
    const Mm6 mm6;
    CHECK(mm6.casting.drains.contains(96));
    CHECK(mm6.casting.unresisted.contains(96));
    CHECK(mm6.casting.undeadOnly.contains(82));
    CHECK_FALSE(mm6.casting.undeadOnly.contains(96));
    CHECK(mm6.casting.outdoorsOnly.at(96) == 498);
    CHECK(mm6.casting.outdoorsOnly.at(98) == 499);
    CHECK_FALSE(mm6r::rules::castAtHour(mm6.casting, 96, 12));
    CHECK(mm6r::rules::castAtHour(mm6.casting, 96, 23));
    CHECK(mm6r::rules::castAtHour(mm6.casting, 96, 4));
    CHECK(mm6.casting.quakes.at(98).ticks == 256);
    CHECK(mm6.casting.quakes.at(98).shake == 8);
    CHECK(mm6.casting.quakes.at(98).rocks.object == 4070); // the exe's rocks (0x429b04)
    CHECK(mm6.casting.quakes.at(98).rocks.count == 50);
    CHECK(mm6.casting.quakes.at(98).rocks.speedRoll == 500);
    CHECK(mm6.casting.perDayText == 428);
    CHECK(mm6.casting.areaBursts.contains(41));
    CHECK(mm6.casting.missiles.contains(41));
    // Once a day at Normal, three times at Master.
    Character one;
    CHECK(mm6r::rules::castsLeftToday(mm6.casting, one, 98, Mastery::Basic));
    one.castsToday[98] = 1;
    CHECK_FALSE(mm6r::rules::castsLeftToday(mm6.casting, one, 98, Mastery::Basic));
    CHECK(mm6r::rules::castsLeftToday(mm6.casting, one, 98, Mastery::Master));
    one.castsToday[98] = 3;
    CHECK_FALSE(mm6r::rules::castsLeftToday(mm6.casting, one, 98, Mastery::Master));
    CHECK(mm6r::rules::castsLeftToday(mm6.casting, one, 96, Mastery::Basic));
}

TEST_CASE("healBy heals up to the full, never the dead") {
    const Mm6 mm6;
    Character one;
    one.hitPoints = 5;
    CHECK(mm6r::rules::healBy(mm6.casting, one, 10, 12));
    CHECK(one.hitPoints == 12);
    one.conditions.at(mm6.casting.unhealed.front()) = 1;
    CHECK_FALSE(mm6r::rules::healBy(mm6.casting, one, 10, 100));
    CHECK(one.hitPoints == 12);
}

TEST_CASE("casting: Create Food and Divine Intervention (read from the exe)") {
    const Mm6 mm6;
    // 1 + a day by mastery for each 10 levels.
    CHECK(mm6r::rules::foodMade(mm6.casting, 78, {.level = 9, .mastery = Mastery::Basic}) == 1);
    CHECK(mm6r::rules::foodMade(mm6.casting, 78, {.level = 10, .mastery = Mastery::Basic}) == 2);
    CHECK(mm6r::rules::foodMade(mm6.casting, 78, {.level = 10, .mastery = Mastery::Master}) == 4);
    CHECK(mm6r::rules::foodMade(mm6.casting, 2, {.level = 10, .mastery = Mastery::Master}) == 0);
    CHECK(mm6.casting.foods.at(78).text == 428);
    // At sunrise and sunset only, once to three times a day.
    CHECK(mm6r::rules::castAtHour(mm6.casting, 88, 5));
    CHECK(mm6r::rules::castAtHour(mm6.casting, 88, 20));
    CHECK_FALSE(mm6r::rules::castAtHour(mm6.casting, 88, 6));
    CHECK_FALSE(mm6r::rules::castAtHour(mm6.casting, 88, 12));
    CHECK(mm6.casting.perDay.at(88) == std::array{1, 2, 3});
    std::array<Character, 2> party{};
    party[0].hitPoints = 1;
    party[1].conditions.at(0) = 5;
    party[1].spellPoints = 2;
    party[0].ageBonus = 115;
    const std::array full{30, 40};
    const std::array spell{10, 20};
    mm6r::rules::intervene(mm6.casting, 88, 0, party, full, spell);
    CHECK(party[0].hitPoints == 30);
    CHECK(party[1].hitPoints == 40);
    CHECK(party[1].spellPoints == 20);
    CHECK(party[1].conditions.at(0) == 0);
    CHECK(party[0].ageBonus == 120); // ten years, no more than 120
    CHECK(party[1].ageBonus == 0);
}

TEST_CASE("casting: Telekinesis clicks at any distance (read from the exe)") {
    const Mm6 mm6;
    CHECK(mm6.casting.farClicks.contains(66));
    // Missiles from the book in the turn-based mode wait for a monster picked.
    CHECK(mm6.casting.targetPicks.contains(2));
    CHECK(mm6.casting.targetPicks.contains(26));
    CHECK_FALSE(mm6.casting.targetPicks.contains(41));
    CHECK_FALSE(mm6.casting.missiles.contains(66));
}

TEST_CASE("gild: Golden Touch turns an item into gold or breaks it (read from the exe)") {
    const Mm6 mm6;
    CHECK(mm6.casting.itemPicks.contains(79));
    mm6r::rules::CharacterItem item{.number = 100};
    // 10 a level in a hundred: level 3 at Expert, 60%.
    auto done = mm6r::rules::gild(mm6.casting, 79, {.level = 3, .mastery = Mastery::Expert}, item, 250,
                                  [](std::size_t) { return std::size_t{29}; });
    CHECK(done.kind == mm6r::rules::Gilded::Kind::Gold);
    CHECK(done.gold == 150);
    done = mm6r::rules::gild(mm6.casting, 79, {.level = 3, .mastery = Mastery::Expert}, item, 250,
                             [](std::size_t) { return std::size_t{30}; });
    CHECK(done.kind == mm6r::rules::Gilded::Kind::Broken);
    CHECK((item.flags & mm6r::rules::kBroken) != 0);
    // Broken, or numbered 400 on: left.
    done = mm6r::rules::gild(mm6.casting, 79, {.level = 10, .mastery = Mastery::Master}, item, 250,
                             [](std::size_t) { return std::size_t{0}; });
    CHECK(done.kind == mm6r::rules::Gilded::Kind::Left);
    mm6r::rules::CharacterItem artifact{.number = 400};
    done = mm6r::rules::gild(mm6.casting, 79, {.level = 10, .mastery = Mastery::Master}, artifact, 250,
                             [](std::size_t) { return std::size_t{0}; });
    CHECK(done.kind == mm6r::rules::Gilded::Kind::Left);
}

TEST_CASE("casting: Telekinesis reaches the hand + 144 a point of its strength, a master anywhere (the "
          "user's rule)") {
    const Mm6 mm6;
    using mm6r::rules::Mastery;
    CHECK(mm6r::rules::farClickReach(mm6.casting, {.level = 1, .mastery = Mastery::Basic}) ==
          doctest::Approx(656.0f));
    CHECK(mm6r::rules::farClickReach(mm6.casting, {.level = 4, .mastery = Mastery::Basic}) ==
          doctest::Approx(1088.0f));
    CHECK(mm6r::rules::farClickReach(mm6.casting, {.level = 4, .mastery = Mastery::Expert}) ==
          doctest::Approx(1664.0f));
    CHECK(mm6r::rules::farClickReach(mm6.casting, {.level = 12, .mastery = Mastery::Expert}) ==
          doctest::Approx(3968.0f));
    CHECK(mm6r::rules::farClickReach(mm6.casting, {.level = 12, .mastery = Mastery::Master}) > 1.0e8f);
}
