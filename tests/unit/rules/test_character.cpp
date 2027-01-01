#include "mm6r/data/item_table.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <ostream>
#include <ranges>
#include <string_view>
#include <vector>

using mm6r::rules::Character;
using mm6r::rules::CharacterRules;
using mm6r::rules::collectEffects;
using mm6r::rules::DamageRange;
using mm6r::rules::EquipmentSlot;
using mm6r::rules::Mastery;
using mm6r::rules::Statistic;

namespace {

constexpr int kYear = 20; // those made here are born in year 0: young

// A few items of the kinds the rules tell apart (the numbers are made up).
mm6r::data::ItemTable testItems() {
    const auto table =
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t1\tWeapon\tSword\t3d3\t2\r\n"
                                    "2\tb\tPike\t1\tWeapon1or2\tSpear\t2d6\t0\r\n"
                                    "3\tc\tShot\t1\tMissile\tBow\t4d2\t1\r\n"
                                    "4\td\tMail\t1\tArmor\tChain\t8\t2\r\n"
                                    "5\te\tBoard\t1\tShield\tShield\t4\t0\r\n"
                                    "6\tf\tRay\t1\tWeapon\tBlaster\t3d5\t8\r\n"
                                    "7\tg\tBand\t1\tRing\tMisc\t0\t0\r\n"
                                    "8\th\tCharm\t1\tAmulet\tMisc\t3\t1\r\n"
                                    "9\ti\tKnife\t1\tWeapon\tDagger\t2d4\t0\r\n"
                                    "10\tj\tPole\t1\tWeapon2\tStaff\t2d4\t0\r\n"
                                    "11\tk\tFlail\t1\tWeapon\tMace\t2d4\t0\r\n",
                                    "ITEMS.TXT")
            .value();
    return mm6r::data::ItemTable::parse(table);
}

// Read once: a test asks for them at every blow.
const CharacterRules& mm6Rules() {
    static const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    return rules;
}

// A level 1 Paladin whose statistics all have the effect 0, holding `items`.
Character paladin(const CharacterRules& rules, std::initializer_list<std::pair<EquipmentSlot, int>> worn) {
    Character c;
    c.classLine = 3;
    c.statistics = {13, 13, 13, 13, 13, 13, 13};
    c.skills.resize(rules.skills.size());
    for (const auto& [slot, number] : worn) {
        c.items.push_back({.number = number});
        c.equipment[static_cast<std::size_t>(slot)] = static_cast<int>(c.items.size());
    }
    return c;
}

void learn(const CharacterRules& rules, Character& c, const char* skill, int level, Mastery mastery) {
    c.skills[static_cast<std::size_t>(rules.skillIndex(skill))] = {.level = level, .mastery = mastery};
}

const mm6r::rules::CombatRules& mm6Combat() {
    static const auto combat = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6").value().combat;
    return combat;
}

// A Random giving each of `values` in turn (modulo what is asked), then 0.
mm6r::rules::Random rollingEach(std::vector<std::size_t> values) {
    auto next = std::make_shared<std::size_t>(0);
    return [values = std::move(values), next](std::size_t count) {
        const std::size_t value = *next < values.size() ? values[*next] : 0;
        ++*next;
        return value % count;
    };
}

// The damage of a blow of `c` with `rolls`.
int blow(const CharacterRules& rules, const Character& c, std::vector<std::size_t> rolls) {
    const auto items = testItems();
    const auto effects = collectEffects(rules, items, c, kYear);
    return mm6r::rules::meleeDamage(rules, mm6Combat(), items, c, effects, {}, rollingEach(std::move(rolls)));
}

int recovery(const CharacterRules& rules, const Character& c) {
    const auto items = testItems();
    return mm6r::rules::meleeRecovery(rules, mm6Combat(), items, c, collectEffects(rules, items, c, kYear));
}

} // namespace

TEST_CASE("raiseSkill: a level costs as many skill points as it is, to 60, read from the exe") {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    using mm6r::rules::raiseSkill;
    using mm6r::rules::SkillRaise;
    const auto sword = static_cast<std::size_t>(rules.skillIndex("sword"));
    mm6r::rules::Character c;
    c.skills.resize(rules.skills.size());
    c.skillPoints = 6;
    CHECK(raiseSkill(c, rules, sword) == SkillRaise::NotKnown);
    CHECK(raiseSkill(c, rules, rules.skills.size()) == SkillRaise::NotKnown);
    c.skills[sword] = {.level = 1, .mastery = mm6r::rules::Mastery::Basic};
    CHECK(mm6r::rules::skillRaiseCost(c, sword) == 2);
    CHECK(raiseSkill(c, rules, sword) == SkillRaise::Can);
    CHECK(c.skills[sword].level == 2);
    CHECK(c.skillPoints == 4);
    CHECK(raiseSkill(c, rules, sword) == SkillRaise::Can);
    CHECK(c.skillPoints == 1);
    CHECK(raiseSkill(c, rules, sword) == SkillRaise::NoPoints);
    CHECK(c.skills[sword].level == 3);
    c.skills[sword].level = 59;
    c.skillPoints = 200;
    CHECK(raiseSkill(c, rules, sword) == SkillRaise::Can);
    CHECK(raiseSkill(c, rules, sword) == SkillRaise::Most);
    CHECK(c.skills[sword].level == 60);
    CHECK(c.skillPoints == 140);
}

TEST_CASE("collectEffects: attack, damage and armor class of what is held and worn") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c = paladin(rules,
                     {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::Armor, 4}, {EquipmentSlot::OffHand, 5}});
    learn(rules, c, "sword", 3, Mastery::Basic);
    learn(rules, c, "chain", 2, Mastery::Expert);
    learn(rules, c, "shield", 2, Mastery::Master);
    const auto e = collectEffects(rules, items, c, kYear);
    CHECK(e.attack == 3 + 2);
    CHECK(e.damage.minimum == 3 + 2);
    CHECK(e.damage.maximum == 9 + 2);
    CHECK(e.shoot == 0);
    CHECK_FALSE(e.shootDamage.has_value());
    // Mail 8 + 2, its skill 2 (×1 at Expert), the board 4 and its skill 2 × 3.
    CHECK(e.armorClass == 10 + 2 + 4 + 6);
    CHECK(e.baseArmorClass == e.armorClass);
}

TEST_CASE("the window's damage is of both hands' weapons, the skill and Might once, as the exe") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto both = paladin(rules, {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::OffHand, 1}});
    learn(rules, both, "sword", 3, Mastery::Basic);
    const auto e = collectEffects(rules, items, both, kYear);
    // The blade's 3d3 + 2 in each hand.
    CHECK(e.damage.minimum == (3 + 2) * 2);
    CHECK(e.damage.maximum == (9 + 2) * 2);
    const auto parts =
        mm6r::rules::modifiersOf(rules, items, both, kYear, {}, mm6r::rules::ModifiedValue::Damage);
    const auto left = std::ranges::find_if(parts, [](const auto& part) {
        return part.source == mm6r::rules::Modifier::Source::Item && part.slot == EquipmentSlot::OffHand;
    });
    REQUIRE(left != parts.end());
    CHECK(left->amount == 3 + 2);
    CHECK(left->amountMax == 9 + 2);
    // A shield in the other hand adds nothing.
    auto shielded = paladin(rules, {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::OffHand, 5}});
    learn(rules, shielded, "sword", 3, Mastery::Basic);
    CHECK(collectEffects(rules, items, shielded, kYear).damage.minimum == 3 + 2);
}

TEST_CASE("meleeDamage rolls the dice of both hands with their bonuses, as the exe") {
    const auto rules = mm6Rules();
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 1}});
    learn(rules, c, "sword", 3, Mastery::Basic);
    // The blade's 3d3 (1 + 2 + 3) and its 2.
    CHECK(blow(rules, c, {0, 1, 2}) == 8);
    // A blade in each hand: both.
    auto both = paladin(rules, {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::OffHand, 1}});
    CHECK(blow(rules, both, {0, 0, 0, 0, 0, 0}) == (3 + 2) * 2);
    // A shield in the other hand adds nothing.
    auto shielded = paladin(rules, {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::OffHand, 5}});
    CHECK(blow(rules, shielded, {0, 0, 0}) == 3 + 2);
    // A pike with the other hand free: a third die.
    auto pike = paladin(rules, {{EquipmentSlot::MainHand, 2}});
    CHECK(blow(rules, pike, {5, 5, 5}) == 18);
    // Weak: half.
    auto weak = c;
    weak.conditions[1] = 1;
    CHECK(blow(rules, weak, {0, 1, 2}) == 4);
    // Bare hands: Might's effect, at least 1.
    CHECK(blow(rules, paladin(rules, {}), {}) == 1);
}

TEST_CASE(
    "meleeDamage: a dagger at Master does three times its damage as many times in a hundred as its skill") {
    const auto rules = mm6Rules();
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 9}});
    learn(rules, c, "dagger", 12, Mastery::Master);
    CHECK(blow(rules, c, {0, 0, 11}) == 2 * 3);
    CHECK(blow(rules, c, {0, 0, 12}) == 2);
    learn(rules, c, "dagger", 12, Mastery::Expert);
    CHECK(blow(rules, c, {0, 0}) == 2);
}

TEST_CASE("weaponStun: a staff and a mace at Master stun as many times in a hundred as their skill") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    const auto stun = [&](const Character& c) {
        return mm6r::rules::weaponStun(rules, mm6Combat(), items, c);
    };
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 10}});
    learn(rules, c, "staff", 8, Mastery::Master);
    CHECK(stun(c).percent == 8);
    CHECK(stun(c).recovery == (4 * 8) + 10);
    CHECK(stun(c).push == doctest::Approx(500.0f));
    c.items[0].flags |= mm6r::rules::kBroken;
    CHECK(stun(c).percent == 0);
    auto mace = paladin(rules, {{EquipmentSlot::MainHand, 11}});
    learn(rules, mace, "mace", 5, Mastery::Master);
    CHECK(stun(mace).percent == 5);
    learn(rules, mace, "mace", 5, Mastery::Expert);
    CHECK(stun(mace).percent == 0);
    auto sword = paladin(rules, {{EquipmentSlot::MainHand, 1}});
    learn(rules, sword, "sword", 8, Mastery::Master);
    CHECK(stun(sword).percent == 0);
    CHECK(stun(paladin(rules, {})).percent == 0);
}

TEST_CASE("meleeRecovery: the slowest weapon, the armor and the shield eased by their mastery, as the exe") {
    const auto rules = mm6Rules();
    const auto ticks = [](int recovery) {
        return static_cast<int>(static_cast<float>(recovery) * 2.1333333f);
    };
    // Bare hands: 100.
    CHECK(recovery(rules, paladin(rules, {})) == ticks(100));
    // A blade 90, mail 20 halved at Expert, a board 10 at none.
    auto c = paladin(rules,
                     {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::Armor, 4}, {EquipmentSlot::OffHand, 5}});
    learn(rules, c, "sword", 3, Mastery::Basic);
    learn(rules, c, "chain", 2, Mastery::Expert);
    CHECK(recovery(rules, c) == ticks(90 + 10 + 10));
    // The board at Master: nothing; the sword at Expert: less its level.
    learn(rules, c, "shield", 1, Mastery::Master);
    learn(rules, c, "sword", 4, Mastery::Expert);
    CHECK(recovery(rules, c) == ticks(90 + 10 - 4));
    // A knife: 60, at least 30.
    CHECK(recovery(rules, paladin(rules, {{EquipmentSlot::MainHand, 9}})) == ticks(60));
    // Speed takes its effect off.
    auto quick = paladin(rules, {{EquipmentSlot::MainHand, 1}});
    quick.statistics[static_cast<std::size_t>(Statistic::Speed)] = 30;
    CHECK(recovery(rules, quick) == ticks(90 - rules.effectOf(30)));
    // The values sharing an effect: the step's from to the next step's from less one.
    const auto [from, to] = rules.effectRange(30);
    CHECK(rules.effectOf(from) == rules.effectOf(30));
    REQUIRE(to.has_value());
    CHECK(rules.effectOf(*to) == rules.effectOf(30));
    CHECK(rules.effectOf(*to + 1) != rules.effectOf(30));
    CHECK(rules.effectOf(from - 1) != rules.effectOf(30));
    CHECK_FALSE(rules.effectRange(100000).second.has_value());
}

TEST_CASE("collectEffects: what the hirelings add, to the skills' levels, Luck and four resistances") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c = paladin(rules,
                     {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::Armor, 4}, {EquipmentSlot::OffHand, 5}});
    learn(rules, c, "sword", 3, Mastery::Basic);
    learn(rules, c, "chain", 2, Mastery::Expert);
    learn(rules, c, "shield", 2, Mastery::Master);
    const mm6r::rules::PartyBonuses party{
        .weaponSkills = 2, .armorSkills = 2, .luck = 5, .elementResistances = 20};
    const auto alone = collectEffects(rules, items, c, kYear);
    const auto e = collectEffects(rules, items, c, kYear, party);
    CHECK(e.attack == 3 + 2 + 2);
    CHECK(e.damage.minimum == alone.damage.minimum); // no damage from the sword's skill at Basic
    // Mail 8 + 2, chain (2 + 2) × 1, the board 4 and shield (2 + 2) × 3.
    CHECK(e.armorClass == 10 + 4 + 4 + 12);
    const auto luck = static_cast<std::size_t>(Statistic::Luck);
    CHECK(e.statistics[luck] == alone.statistics[luck] + 5);
    CHECK(e.baseStatistics[luck] == alone.baseStatistics[luck]);
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(e.resistances[i] == alone.resistances[i] + 20);
    }
    CHECK(e.resistances[4] == alone.resistances[4]);

    // A blaster's shot is its attack, the levels multiplied too (read from the exe).
    auto gunner = paladin(rules, {{EquipmentSlot::MainHand, 6}});
    learn(rules, gunner, "blaster", 2, Mastery::Master);
    const auto shot = collectEffects(rules, items, gunner, kYear, party);
    CHECK(shot.attack == ((2 + 2) * 3) + 8);
    CHECK(shot.shoot == shot.attack);
}

TEST_CASE("collectEffects: the spells on a character and on the party, as now") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::Armor, 4}});
    learn(rules, c, "sword", 3, Mastery::Basic);
    const auto alone = collectEffects(rules, items, c, kYear);
    const auto on = [&](std::string_view name, int power) {
        c.buffs.at(rules.buffs.slot(name).value()) = {.expires = 1000, .power = power, .mastery = 1};
    };
    on("attack", 7);     // Bless
    on("damage", 6);     // Heroism
    on("armorClass", 9); // Stone Skin
    on("might", 20);     // Power
    on("luck", 12);      // Lucky Day
    const auto e = collectEffects(rules, items, c, kYear);
    const auto might = static_cast<std::size_t>(Statistic::Might);
    const auto luck = static_cast<std::size_t>(Statistic::Luck);
    CHECK(e.statistics[might] == alone.statistics[might] + 20);
    CHECK(e.baseStatistics[might] == alone.baseStatistics[might]);
    CHECK(e.statistics[luck] == alone.statistics[luck] + 12);
    const int mightGain = rules.effectOf(13 + 20) - rules.effectOf(13);
    CHECK(e.attack == alone.attack + 7);
    CHECK(e.shoot == alone.shoot + 7);
    CHECK(e.damage.minimum == alone.damage.minimum + 6 + mightGain);
    CHECK(e.damage.maximum == alone.damage.maximum + 6 + mightGain);
    CHECK(e.armorClass == alone.armorClass + 9);
    CHECK(e.baseArmorClass == alone.baseArmorClass);
    // Heroism in a blow too.
    c.buffs.at(rules.buffs.slot("might").value()) = {};
    CHECK(blow(rules, c, {0}) == blow(rules, paladin(rules, {{EquipmentSlot::MainHand, 1}}), {0}) + 6);

    // The party's Protection from Magic, its fifth resistance.
    mm6r::rules::Buffs party{};
    party.at(rules.buffs.slot("magic", true).value()) = {.expires = 1000, .power = 15, .mastery = 2};
    mm6r::rules::PartyBonuses bonuses;
    mm6r::rules::partyBuffBonuses(rules, party, bonuses);
    const auto shielded = collectEffects(rules, items, c, kYear, bonuses);
    CHECK(shielded.resistances[4] == alone.resistances[4] + 15);
    CHECK(shielded.resistances[0] == alone.resistances[0]);
    CHECK(shielded.baseResistances[4] == alone.baseResistances[4]);
}

TEST_CASE("meleeRecovery: haste takes 25 off, to 0 at least") {
    const auto rules = mm6Rules();
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 1}});
    const int before = recovery(rules, c);
    c.buffs.at(rules.buffs.slot("haste").value()) = {.expires = 1000, .mastery = 1};
    CHECK(recovery(rules, c) == static_cast<int>(static_cast<float>(90 - 25) * 2.1333333f));
    CHECK(recovery(rules, c) < before);
}

TEST_CASE("putBuff keeps the one that lasts longer; expireBuffs ends them past their time") {
    const auto rules = mm6Rules();
    mm6r::rules::Buff slot;
    mm6r::rules::putBuff(slot, {.expires = 500, .power = 3, .mastery = 1});
    mm6r::rules::putBuff(slot, {.expires = 400, .power = 20, .mastery = 3}); // stronger, sooner over
    CHECK(slot.power == 3);
    mm6r::rules::putBuff(slot, {.expires = 600, .power = 1, .mastery = 1}); // weaker, longer
    CHECK(slot.power == 1);
    CHECK(slot.expires == 600);

    std::array<Character, 2> party{};
    const auto haste = rules.buffs.slot("haste").value();
    const auto bless = rules.buffs.slot("attack").value();
    party[0].buffs.at(haste) = {.expires = 1000, .mastery = 1};
    party[0].buffs.at(bless) = {.expires = 2000, .power = 5, .mastery = 1};
    mm6r::rules::Buffs partyBuffs{};
    partyBuffs.at(0) = {.expires = 1500, .power = 4, .mastery = 1};
    const auto weak = rules.buffs.hasteEnds.value();
    mm6r::rules::expireBuffs(rules, party, partyBuffs, 1000); // at its end, not yet past
    CHECK(party[0].buffs.at(haste).active());
    mm6r::rules::expireBuffs(rules, party, partyBuffs, 1001);
    CHECK_FALSE(party[0].buffs.at(haste).active());
    CHECK(party[0].conditions.at(weak) == 1001); // weak once haste ends
    CHECK(party[0].buffs.at(bless).active());
    CHECK(partyBuffs.at(0).active());
    mm6r::rules::expireBuffs(rules, party, partyBuffs, 2500);
    CHECK_FALSE(party[0].buffs.at(bless).active());
    CHECK_FALSE(partyBuffs.at(0).active());
    CHECK(party[1].conditions.at(weak) == 0);
}

TEST_CASE("expireBuffs ends what its caster holds up once they cannot act, unless it is free") {
    const auto rules = mm6Rules();
    const auto fly = rules.buffs.slot("fly", true).value();
    const auto waterWalk = rules.buffs.slot("waterWalk", true).value();
    const auto eye = rules.buffs.slot("wizardEye", true).value();
    const mm6r::rules::Buff cast{.expires = 5000, .mastery = 2, .caster = 2};
    for (const std::size_t condition : rules.conditionsUnable) {
        CAPTURE(condition);
        std::array<Character, 4> party{};
        mm6r::rules::Buffs buffs{};
        buffs.at(fly) = cast;
        buffs.at(waterWalk) = cast;
        buffs.at(eye) = cast;
        party[0].conditions.at(condition) = 1; // another than the caster
        mm6r::rules::expireBuffs(rules, party, buffs, 1000);
        CHECK(buffs.at(fly).active());
        party[1].conditions.at(condition) = 1;
        buffs.at(waterWalk).free = true;
        mm6r::rules::expireBuffs(rules, party, buffs, 1000);
        CHECK_FALSE(buffs.at(fly).active());
        CHECK(buffs.at(waterWalk).active());
        CHECK(buffs.at(eye).active()); // goes on by itself
    }
}

TEST_CASE("collectEffects: a weapon for one or two hands gets a die with the other hand free") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto twoHands = paladin(rules, {{EquipmentSlot::MainHand, 2}});
    learn(rules, twoHands, "spear", 4, Mastery::Master);
    const auto e = collectEffects(rules, items, twoHands, kYear);
    CHECK(e.damage.minimum == 3 + 4);
    CHECK(e.damage.maximum == 18 + 4);
    CHECK(e.armorClass == 4); // the spear's skill at Master
    const auto oneHand = paladin(rules, {{EquipmentSlot::MainHand, 2}, {EquipmentSlot::OffHand, 5}});
    CHECK(collectEffects(rules, items, oneHand, kYear).damage.maximum == 12);
}

TEST_CASE("collectEffects: Might, the bow, the blaster and no weapon") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c = paladin(rules, {{EquipmentSlot::Bow, 3}});
    c.statistics[static_cast<std::size_t>(Statistic::Might)] = 25; // effect 5
    learn(rules, c, "bow", 2, Mastery::Basic);
    auto e = collectEffects(rules, items, c, kYear);
    CHECK(e.damage.minimum == 5); // no weapon: Might alone
    CHECK(e.damage.maximum == 5);
    CHECK(e.shoot == 2 + 1);
    REQUIRE(e.shootDamage.has_value());
    CHECK(e.shootDamage.value_or(DamageRange{}).minimum == 4 + 1); // Might does not add to a bow
    auto gunner = paladin(rules, {{EquipmentSlot::MainHand, 6}, {EquipmentSlot::Bow, 3}});
    gunner.statistics[static_cast<std::size_t>(Statistic::Might)] = 25;
    learn(rules, gunner, "blaster", 2, Mastery::Master);
    e = collectEffects(rules, items, gunner, kYear);
    CHECK(e.attack == (2 * 3) + 8);
    auto expert = gunner;
    learn(rules, expert, "blaster", 2, Mastery::Expert);
    CHECK(collectEffects(rules, items, expert, kYear).attack == (2 * 2) + 8);
    CHECK(e.damage.minimum == 3 + 8);
    CHECK(e.shoot == e.attack);
    REQUIRE(e.shootDamage.has_value());
    CHECK(e.shootDamage.value_or(DamageRange{}).maximum == 15 + 8);
}

TEST_CASE("collectEffects: the main condition scales the base, the bonus comes after") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c = paladin(rules, {});
    c.statistics[static_cast<std::size_t>(Statistic::Might)] = 17;
    c.statisticBonuses[static_cast<std::size_t>(Statistic::Might)] = 10;
    const auto insane = std::ranges::find(rules.conditions, "insane", &mm6r::rules::ConditionDef::key);
    const auto weak = std::ranges::find(rules.conditions, "weak", &mm6r::rules::ConditionDef::key);
    c.conditions[static_cast<std::size_t>(insane - rules.conditions.begin())] = 1;
    c.conditions[static_cast<std::size_t>(weak - rules.conditions.begin())] = 1;
    const auto e = collectEffects(rules, items, c, kYear);
    REQUIRE(e.condition.has_value());
    CHECK(rules.conditions[*e.condition].key == "insane");
    CHECK(e.statistics[static_cast<std::size_t>(Statistic::Might)] == (17 * 2) + 10);
    CHECK(e.baseStatistics[static_cast<std::size_t>(Statistic::Might)] == 17);
}

TEST_CASE("collectEffects: the bonuses of worn items add to both columns, after the condition") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c =
        paladin(rules, {{EquipmentSlot::Armor, 4}, {EquipmentSlot::MainHand, 1}, {EquipmentSlot::Ring1, 7}});
    c.statistics[static_cast<std::size_t>(Statistic::Might)] = 17;
    c.items[0].bonus = 1; // STDITEMS row 1: Might
    c.items[0].bonusStrength = 5;
    c.items[1].special = 25; // SPCITEMS row 25: of Power, +5 level
    c.items[2].special = 1;  // of Protection: +10 to four resistances
    c.items.push_back({.number = 5, .bonus = 10, .bonusStrength = 7}); // armor class, but not worn
    const auto drunk = std::ranges::find(rules.conditions, "drunk", &mm6r::rules::ConditionDef::key);
    c.conditions[static_cast<std::size_t>(drunk - rules.conditions.begin())] = 1;
    const auto e = collectEffects(rules, items, c, kYear);
    // Measured in the original (save "Bonuses2"): Might 17 drunk with +5 shows 13 / 22.
    CHECK(e.statistics[static_cast<std::size_t>(Statistic::Might)] == (17 / 2) + 5);
    CHECK(e.baseStatistics[static_cast<std::size_t>(Statistic::Might)] == 17 + 5);
    CHECK(e.level == 6);
    CHECK(e.baseLevel == 6);
    CHECK(e.resistances == std::array<int, 5>{10, 10, 10, 10, 0});
    CHECK(e.baseResistances == e.resistances);
    CHECK(e.armorClass == 10 - 6); // the mail and drunk Speed 2; the board in the bag adds nothing
    auto sober = c;
    sober.conditions = {};
    sober.items[0].bonus = 0;
    sober.items[1].special = 0;
    const auto plain = collectEffects(rules, items, sober, kYear);
    sober.items[0].bonus = 8; // Hit Points
    sober.items[0].bonusStrength = 10;
    CHECK(collectEffects(rules, items, sober, kYear).fullHitPoints == plain.fullHitPoints + 10);
}

namespace {

using mm6r::rules::ModifiedValue;
using mm6r::rules::Modifier;

// The sum of the parts, the least and the most.
DamageRange summed(const std::vector<Modifier>& parts) {
    DamageRange sum;
    for (const auto& part : parts) {
        sum.minimum += part.amount;
        sum.maximum += part.amountMax;
    }
    return sum;
}

int amountOf(const std::vector<Modifier>& parts, Modifier::Source source,
             std::optional<EquipmentSlot> slot = std::nullopt) {
    int sum = 0;
    for (const auto& part : parts) {
        if (part.source == source && (!slot || part.slot == slot)) {
            sum += part.amount;
        }
    }
    return sum;
}

} // namespace

TEST_CASE("modifiersOf: the parts of each value add up to what the window shows, each from where it comes") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c = paladin(rules, {{EquipmentSlot::Armor, 4},
                             {EquipmentSlot::MainHand, 1},
                             {EquipmentSlot::Ring1, 7},
                             {EquipmentSlot::OffHand, 5},
                             {EquipmentSlot::Bow, 3}});
    learn(rules, c, "sword", 3, Mastery::Expert);
    learn(rules, c, "chain", 2, Mastery::Expert);
    learn(rules, c, "shield", 2, Mastery::Master);
    learn(rules, c, "bow", 4, Mastery::Basic);
    c.statistics[static_cast<std::size_t>(Statistic::Might)] = 17;
    c.statisticBonuses[static_cast<std::size_t>(Statistic::Might)] = 3;
    c.items[0].bonus = 1; // STDITEMS row 1: Might
    c.items[0].bonusStrength = 5;
    c.items[1].special = 25; // of Power: +5 level
    c.items[2].special = 1;  // of Protection: +10 to four resistances
    c.items[2].bonus = 8;    // Hit Points
    c.items[2].bonusStrength = 10;
    c.resistanceBonuses[0] = 4;
    c.levelBonus = 2;
    c.armorClassBonus = 3;
    const auto drunk = std::ranges::find(rules.conditions, "drunk", &mm6r::rules::ConditionDef::key);
    c.conditions[static_cast<std::size_t>(drunk - rules.conditions.begin())] = 1;
    c.buffs.at(rules.buffs.slot("might").value()) = {.expires = 1000, .power = 20, .mastery = 1};
    c.buffs.at(rules.buffs.slot("damage").value()) = {.expires = 1000, .power = 6, .mastery = 1};
    c.buffs.at(rules.buffs.slot("attack").value()) = {.expires = 1000, .power = 7, .mastery = 1};
    c.buffs.at(rules.buffs.slot("armorClass").value()) = {.expires = 1000, .power = 9, .mastery = 1};
    mm6r::rules::PartyBonuses party{.weaponSkills = 2, .armorSkills = 2, .luck = 5, .elementResistances = 20};
    party.spellResistances[4] = 15;
    const auto e = collectEffects(rules, items, c, kYear, party);
    // Nothing here is raised to a least: the parts alone make each value.
    const auto of = [&](ModifiedValue what, std::size_t index = 0) {
        auto parts = mm6r::rules::modifiersOf(rules, items, c, kYear, party, what, index);
        CHECK(std::ranges::none_of(parts,
                                   [](const Modifier& m) { return m.source == Modifier::Source::Least; }));
        return parts;
    };

    for (std::size_t s = 0; s < mm6r::rules::kStatistics; ++s) {
        CAPTURE(s);
        CHECK(summed(of(ModifiedValue::Statistic, s)).minimum == e.statistics[s]);
    }
    for (std::size_t i = 0; i < e.resistances.size(); ++i) {
        CAPTURE(i);
        CHECK(summed(of(ModifiedValue::Resistance, i)).minimum == e.resistances[i]);
    }
    CHECK(summed(of(ModifiedValue::Level)).minimum == e.level);
    CHECK(summed(of(ModifiedValue::HitPoints)).minimum == e.fullHitPoints);
    CHECK(summed(of(ModifiedValue::SpellPoints)).minimum == e.fullSpellPoints);
    CHECK(summed(of(ModifiedValue::ArmorClass)).minimum == e.armorClass);
    CHECK(summed(of(ModifiedValue::Attack)).minimum == e.attack);
    CHECK(summed(of(ModifiedValue::Shoot)).minimum == e.shoot);
    const auto damage = summed(of(ModifiedValue::Damage));
    CHECK(damage.minimum == e.damage.minimum);
    CHECK(damage.maximum == e.damage.maximum);
    REQUIRE(e.shootDamage.has_value());
    const auto shot = summed(of(ModifiedValue::ShootDamage));
    CHECK(shot.minimum == e.shootDamage->minimum);
    CHECK(shot.maximum == e.shootDamage->maximum);

    // Might 17 drunk: halved by the condition; +3 for a while, +5 of the mail, +20 of the spell.
    const auto might = of(ModifiedValue::Statistic, static_cast<std::size_t>(Statistic::Might));
    CHECK(amountOf(might, Modifier::Source::Base) == 17);
    CHECK(amountOf(might, Modifier::Source::Condition) == (17 / 2) - 17);
    CHECK(amountOf(might, Modifier::Source::Bonus) == 3);
    CHECK(amountOf(might, Modifier::Source::Item, EquipmentSlot::Armor) == 5);
    CHECK(amountOf(might, Modifier::Source::Spell) == 20);
    const auto condition = std::ranges::find(might, Modifier::Source::Condition, &Modifier::source);
    REQUIRE(condition != might.end());
    CHECK(condition->condition == e.condition);
    const auto spell = std::ranges::find(might, Modifier::Source::Spell, &Modifier::source);
    REQUIRE(spell != might.end());
    CHECK(spell->key == "might");
    // Luck: the hirelings' 5.
    CHECK(amountOf(of(ModifiedValue::Statistic, static_cast<std::size_t>(Statistic::Luck)),
                   Modifier::Source::Hirelings) == 5);
    // Fire: +10 of the ring, +4 for a while, +20 of the hirelings.
    const auto fire = of(ModifiedValue::Resistance, 0);
    CHECK(amountOf(fire, Modifier::Source::Item, EquipmentSlot::Ring1) == 10);
    CHECK(amountOf(fire, Modifier::Source::Bonus) == 4);
    CHECK(amountOf(fire, Modifier::Source::Hirelings) == 20);
    CHECK(amountOf(of(ModifiedValue::Resistance, 4), Modifier::Source::Spell) == 15);
    // The level: +2 for a while, +5 of the sword of Power.
    const auto level = of(ModifiedValue::Level);
    CHECK(amountOf(level, Modifier::Source::Bonus) == 2);
    CHECK(amountOf(level, Modifier::Source::Item, EquipmentSlot::MainHand) == 5);
    // Hit points: +10 of the ring; the class's start, its points a level
    // times the level, the five levels of the sword, Endurance's effect.
    const auto hit = of(ModifiedValue::HitPoints);
    const auto& points = rules.classes[c.classLine].hitPoints;
    const int each = points.perLevel.at(static_cast<std::size_t>(c.tier));
    CHECK(amountOf(hit, Modifier::Source::Item, EquipmentSlot::Ring1) == 10);
    CHECK(amountOf(hit, Modifier::Source::Base) == points.base);
    CHECK(amountOf(hit, Modifier::Source::Class) == each * c.level);
    CHECK(amountOf(hit, Modifier::Source::Bonus) == each * 2);
    CHECK(amountOf(hit, Modifier::Source::Item, EquipmentSlot::MainHand) == each * 5);
    // Endurance's effect: of its lasting value, and what the condition
    // (drunk) changes of it, together that of the value now.
    const auto ofEndurance = [](const Modifier& m) { return m.statistic == Statistic::Endurance; };
    int enduranceSum = 0;
    for (const auto& m : hit | std::views::filter(ofEndurance)) {
        enduranceSum += m.amount;
    }
    CHECK(enduranceSum ==
          each * rules.effectOf(e.statistics[static_cast<std::size_t>(Statistic::Endurance)]));
    const auto classPart = std::ranges::find(hit, Modifier::Source::Class, &Modifier::source);
    REQUIRE(classPart != hit.end());
    CHECK(classPart->each == each);
    // Endurance 13 has no effect; drunk, half of it, takes some: that part
    // alone, the change of the statistic from the lasting 13.
    CHECK(
        std::ranges::none_of(hit, [](const Modifier& m) { return m.source == Modifier::Source::Statistic; }));
    const auto drunkPart = std::ranges::find_if(hit, [](const Modifier& m) {
        return m.source == Modifier::Source::Condition && m.statistic == Statistic::Endurance;
    });
    REQUIRE(drunkPart != hit.end());
    CHECK(drunkPart->each == each);
    CHECK(drunkPart->condition == e.condition);
    CHECK(c.statistics[static_cast<std::size_t>(Statistic::Endurance)] + drunkPart->value ==
          e.statistics[static_cast<std::size_t>(Statistic::Endurance)]);
    // Might in the damage: its lasting value's effect (17 and the item's 5),
    // the temporary +3 and the spell's +20 as one change, the condition's last.
    const auto damageParts = of(ModifiedValue::Damage);
    const auto ofMight = [](const Modifier& m) { return m.statistic == Statistic::Might; };
    int mightSum = 0;
    for (const auto& m : damageParts | std::views::filter(ofMight)) {
        mightSum += m.amount;
    }
    CHECK(mightSum == rules.effectOf(e.statistics[static_cast<std::size_t>(Statistic::Might)]));
    const auto lastingMight = std::ranges::find_if(damageParts, [](const Modifier& m) {
        return m.source == Modifier::Source::Statistic && m.statistic == Statistic::Might;
    });
    REQUIRE(lastingMight != damageParts.end());
    CHECK(lastingMight->value == 17 + 5);
    const auto temporaryMight = std::ranges::find_if(damageParts, [](const Modifier& m) {
        return m.source == Modifier::Source::Bonus && m.statistic == Statistic::Might;
    });
    REQUIRE(temporaryMight != damageParts.end());
    CHECK(temporaryMight->value == 3 + 20);
    CHECK(temporaryMight->amount == rules.effectOf(17 + 5 + 23) - rules.effectOf(17 + 5));
    // Armor class: the mail 8 + 2, its skill (2 + 2) x 1, Stone Skin 9, +3 for a while.
    const auto armor = of(ModifiedValue::ArmorClass);
    CHECK(amountOf(armor, Modifier::Source::Item, EquipmentSlot::Armor) == 10);
    CHECK(amountOf(armor, Modifier::Source::Skill, EquipmentSlot::Armor) == 4);
    // The skill's level (with the party's 2) and Speed's value, to show how they make it.
    const auto armorSkill = std::ranges::find_if(armor, [](const Modifier& m) {
        return m.source == Modifier::Source::Skill && m.slot == EquipmentSlot::Armor;
    });
    REQUIRE(armorSkill != armor.end());
    CHECK(armorSkill->value == 4);
    CHECK(armorSkill->each == 0);
    const auto speed = std::ranges::find_if(armor, [](const Modifier& m) {
        return m.source == Modifier::Source::Statistic && m.statistic == Statistic::Speed;
    });
    if (speed != armor.end()) {
        CHECK(speed->value == e.statistics[static_cast<std::size_t>(Statistic::Speed)]);
        CHECK(speed->amount == rules.effectOf(speed->value));
    }
    CHECK(amountOf(armor, Modifier::Source::Spell) == 9);
    CHECK(amountOf(armor, Modifier::Source::Bonus) == 3);
    // The damage: Heroism 6.
    CHECK(amountOf(of(ModifiedValue::Damage), Modifier::Source::Spell) == 6);

    // Nothing to shoot with: no parts.
    auto bare = paladin(rules, {});
    CHECK(mm6r::rules::modifiersOf(rules, items, bare, kYear, {}, ModifiedValue::ShootDamage).empty());
}

TEST_CASE("importCharacter reorders the statistics of a save and reads the skills") {
    const auto rules = mm6Rules();
    mm6r::data::SavedCharacter saved;
    saved.name = "Ann";
    saved.classIndex = 13; // the Archer line at tier 1
    saved.statistics[static_cast<std::size_t>(mm6r::data::SavedStatistic::Speed)] = {.base = 9, .bonus = 1};
    saved.statistics[static_cast<std::size_t>(mm6r::data::SavedStatistic::Accuracy)] = {.base = 20,
                                                                                        .bonus = 0};
    saved.skills[5] = 0x43; // Bow 3, Expert
    saved.levelBase = 4;
    saved.birthYear = 1140;
    saved.spellbookSchool = 6;
    saved.quickSpell = 9;
    const auto c = mm6r::rules::importCharacter(saved, rules);
    REQUIRE(c.ok());
    CHECK(c.value().spellbookSchool == 6);
    CHECK(c.value().quickSpell == 9);
    CHECK(c.value().attackSpell == 0); // not in saves
    CHECK(rules.classes[c.value().classLine].key == "archer");
    CHECK(c.value().tier == 1);
    CHECK(c.value().statistics[static_cast<std::size_t>(Statistic::Accuracy)] == 20);
    CHECK(c.value().statistics[static_cast<std::size_t>(Statistic::Speed)] == 9);
    CHECK(c.value().statisticBonuses[static_cast<std::size_t>(Statistic::Speed)] == 1);
    CHECK(c.value().skills[5].level == 3);
    CHECK(c.value().skills[5].mastery == Mastery::Expert);
    CHECK(c.value().level == 4);
    CHECK(mm6r::rules::age(c.value(), 1165) == 25);
    saved.classIndex = 18;
    CHECK_FALSE(mm6r::rules::importCharacter(saved, rules).ok());
}

TEST_CASE("Tab's order: the next who can act, left to right and round again") {
    const auto loaded = mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(loaded.ok());
    const auto& rules = loaded.value();
    std::vector<mm6r::rules::Character> party(4);
    const auto conditionOf = [&](std::string_view key) {
        for (std::size_t i = 0; i < rules.conditions.size(); ++i) {
            if (rules.conditions[i].key == key) {
                return i;
            }
        }
        FAIL("no condition ", key);
        return std::size_t{0};
    };
    CHECK(mm6r::rules::nextAble(party, rules, 0) == 1);
    CHECK(mm6r::rules::nextAble(party, rules, 3) == 0); // round again to the leftmost
    party[1].conditions.at(conditionOf("dead")) = 1;
    party[2].conditions.at(conditionOf("asleep")) = 1;
    CHECK(mm6r::rules::nextAble(party, rules, 0) == 3);     // past the dead and the sleeping
    CHECK(mm6r::rules::nextAble(party, rules, 3, -1) == 0); // leftwards past them
    CHECK(mm6r::rules::nextAble(party, rules, 0, -1) == 3); // round again to the rightmost
    party[2].conditions.at(conditionOf("asleep")) = 0;
    party[2].conditions.at(conditionOf("drunk")) = 1; // drunk still acts
    CHECK(mm6r::rules::nextAble(party, rules, 0) == 2);
    for (const auto* key : {"stoned", "unconscious", "paralyzed", "eradicated"}) {
        mm6r::rules::Character one;
        one.conditions.at(conditionOf(key)) = 1;
        CHECK_FALSE(mm6r::rules::canAct(one, rules));
    }
    // Only the one selected can act: it stays; none can: none.
    party[0].conditions.at(conditionOf("unconscious")) = 1;
    party[2].conditions.at(conditionOf("stoned")) = 1;
    CHECK(mm6r::rules::nextAble(party, rules, 3) == 3);
    party[3].conditions.at(conditionOf("dead")) = 1;
    CHECK_FALSE(mm6r::rules::nextAble(party, rules, 3).has_value());
}

TEST_CASE("Who acts next: the first ready who has not acted this round, as the exe") {
    const auto loaded = mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(loaded.ok());
    const auto& rules = loaded.value();
    const auto accuracy = Statistic::Accuracy;
    std::vector<mm6r::rules::Character> party(4);
    std::vector<bool> acted;
    using mm6r::rules::nextToAct;
    // A round: each once, left to right.
    CHECK(nextToAct(party, rules, accuracy, acted) == 0);
    CHECK(nextToAct(party, rules, accuracy, acted) == 1);
    // The third recovering: the fourth, then the third when it is ready.
    party[2].recovery = 50;
    CHECK(nextToAct(party, rules, accuracy, acted) == 3);
    party[2].recovery = 0;
    CHECK(nextToAct(party, rules, accuracy, acted) == 2);
    // All four have acted: a new round from the first.
    CHECK(nextToAct(party, rules, accuracy, acted) == 0);
    // The rest recovering, the first ready again although it acted this
    // round: of those ready the highest bonus to accuracy.
    party[1].recovery = party[2].recovery = party[3].recovery = 50;
    CHECK(nextToAct(party, rules, accuracy, acted) == 0);
    party[3].recovery = 0;
    party[3].statisticBonuses[static_cast<std::size_t>(accuracy)] = 2;
    CHECK(nextToAct(party, rules, accuracy, acted) == 3); // it has not acted this round
    CHECK(nextToAct(party, rules, accuracy, acted) == 3); // the higher bonus of the two ready
    // None ready: none.
    party[0].recovery = party[3].recovery = 50;
    CHECK_FALSE(nextToAct(party, rules, accuracy, acted).has_value());
}

TEST_CASE("collectEffects: what the exe does, read from it (ADR-0013)") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    // Age: at 55, Might 20 is 75 % of it, 15 (effect 1, not 3).
    auto old = paladin(rules, {});
    old.statistics[static_cast<std::size_t>(Statistic::Might)] = 20;
    old.birthYear = 1110;
    CHECK(collectEffects(rules, items, old, 1165).statistics[static_cast<std::size_t>(Statistic::Might)] ==
          15);
    CHECK(collectEffects(rules, items, old, 1150).statistics[static_cast<std::size_t>(Statistic::Might)] ==
          20);
    // A broken item gives nothing.
    auto worn = paladin(rules, {{EquipmentSlot::Armor, 4}});
    CHECK(collectEffects(rules, items, worn, kYear).armorClass == 10);
    worn.items[0].flags = mm6r::rules::kBroken;
    CHECK(collectEffects(rules, items, worn, kYear).armorClass == 0);
    // An amulet adds its numbers to the armor class.
    const auto charmed = paladin(rules, {{EquipmentSlot::Amulet, 8}});
    CHECK(collectEffects(rules, items, charmed, kYear).armorClass == 4);
    // The armor class bonus is bounded with it: below 0 with the bonus, 0.
    auto bare = paladin(rules, {});
    bare.statistics[static_cast<std::size_t>(Statistic::Speed)] = 0; // effect -6
    bare.armorClassBonus = 3;
    const auto e = collectEffects(rules, items, bare, kYear);
    CHECK(e.baseArmorClass == 0);
    CHECK(e.armorClass == 0);
    // A Knight gets no spell points, not even of items.
    auto knight = paladin(rules, {});
    knight.classLine = 0;
    CHECK(collectEffects(rules, items, knight, kYear).fullSpellPoints == 0);
}

TEST_CASE("canLearn: a skill the class can have and the character has not yet, read from the exe") {
    const auto rules = mm6Rules();
    auto c = paladin(rules, {});
    CHECK(mm6r::rules::canLearn(c, rules, "mind"));
    CHECK_FALSE(mm6r::rules::canLearn(c, rules, "fire")); // never a Paladin's
    learn(rules, c, "mind", 1, Mastery::Basic);
    CHECK_FALSE(mm6r::rules::canLearn(c, rules, "mind")); // had
    CHECK_FALSE(mm6r::rules::canLearn(c, rules, "nothing"));
}

TEST_CASE("hasSkillFor: an item of a skill's group needs the skill, read from the exe") {
    const auto rules = mm6Rules();
    auto c = paladin(rules, {});
    const auto item = [](std::uint32_t number, const char* group) {
        mm6r::data::Item made;
        made.number = number;
        made.skillGroup = group;
        return made;
    };
    const auto sword = item(1, "Sword");
    const auto club = item(58, "Club");
    const auto ring = item(137, "Misc");
    c.skills.at(static_cast<std::size_t>(rules.skillIndex("sword"))) = {};
    CHECK_FALSE(mm6r::rules::hasSkillFor(c, rules, sword));
    CHECK(mm6r::rules::hasSkillFor(c, rules, club));
    CHECK(mm6r::rules::hasSkillFor(c, rules, ring));
    learn(rules, c, "sword", 1, Mastery::Basic);
    CHECK(mm6r::rules::hasSkillFor(c, rules, sword));
}

TEST_CASE("collectEffects: an artifact worn adds and takes away by its number, read from the exe") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    auto c = paladin(rules, {{EquipmentSlot::Ring1, 428}}); // +100 Intellect, -40 Might
    const auto might = static_cast<std::size_t>(Statistic::Might);
    const auto intellect = static_cast<std::size_t>(Statistic::Intellect);
    const auto e = collectEffects(rules, items, c, kYear);
    CHECK(e.baseStatistics[intellect] == 13 + 100);
    CHECK(e.baseStatistics[might] == 13 - 40);
    c.items[0].flags |= mm6r::rules::kBroken; // broken, it gives nothing
    const auto broken = collectEffects(rules, items, c, kYear);
    CHECK(broken.baseStatistics[intellect] == 13);
    CHECK(rules.itemBonuses.artifacts.size() == 28); // 401-429 but 405
}

TEST_CASE("arrowDamage: the bow's dice and bonus alone, halved when weak, as the exe") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    const auto combat = mm6Combat();
    auto c = paladin(rules, {{EquipmentSlot::Bow, 3}});
    learn(rules, c, "bow", 5, Mastery::Expert);
    CHECK(mm6r::rules::hasBow(items, c));
    // 4d2 + 1: the dice 1 each with rolls of 0, 2 each with rolls of 1.
    CHECK(mm6r::rules::arrowDamage(combat, items, c, rollingEach({0, 0, 0, 0})) == 4 + 1);
    CHECK(mm6r::rules::arrowDamage(combat, items, c, rollingEach({1, 1, 1, 1})) == 8 + 1);
    c.conditions.at(static_cast<std::size_t>(combat.weakCondition)) = 1;
    CHECK(mm6r::rules::arrowDamage(combat, items, c, rollingEach({1, 1, 1, 1})) == 9 / 2);
    const auto bare = paladin(rules, {{EquipmentSlot::MainHand, 1}});
    CHECK_FALSE(mm6r::rules::hasBow(items, bare));
    CHECK(mm6r::rules::arrowDamage(combat, items, bare, rollingEach({1, 1})) == 0);
}

TEST_CASE("weapons that slay do twice their own damage to their kinds, as the exe") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    const auto combat = mm6Combat();
    const auto struck = [&](const Character& c, int kind) {
        return mm6r::rules::meleeDamage(rules, combat, items, c, collectEffects(rules, items, c, kYear), {},
                                        rollingEach({0, 0, 0, 0, 0, 0}), kind);
    };
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 1}});
    const int plain = struck(c, 24);
    c.items[0].special = 39; // demons
    CHECK(struck(c, 24) == plain);
    const int more = struck(c, 25) - plain; // the weapon's own again
    CHECK(more > 0);
    CHECK(struck(c, 30) == plain + more);
    CHECK(struck(c, 31) == plain);
    c.items[0].special = 40; // dragons
    CHECK(struck(c, 30) == plain);
    CHECK(struck(c, 31) == plain + more);
    CHECK(struck(c, 42) == plain + more);
    CHECK(struck(c, 43) == plain);
    CHECK(combat.slayItems.at(402).first == 25);
    CHECK(combat.slayItems.at(402).last == 42);

    auto archer = paladin(rules, {{EquipmentSlot::Bow, 3}});
    archer.items[0].special = 40;
    CHECK(mm6r::rules::arrowDamage(combat, items, archer, rollingEach({0, 0, 0, 0}), 40) == 2 * (4 + 1));
    CHECK(mm6r::rules::arrowDamage(combat, items, archer, rollingEach({0, 0, 0, 0}), 1) == 4 + 1);
}

TEST_CASE("a swift weapon recovers 20 sooner, and the arrows of a bow of Carnage explode, as the exe") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    const auto combat = mm6Combat();
    CHECK(combat.swiftRecovery == 20);
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 1}, {EquipmentSlot::Bow, 3}});
    const int before = recovery(rules, c);
    c.items[0].special = 59;
    const int swift = recovery(rules, c);
    CHECK(swift < before);
    c.items[0].special = 41;
    CHECK(recovery(rules, c) == swift);
    c.items[0].special = 0;
    c.items[1].special = 59; // the bow's is for its shots
    CHECK(recovery(rules, c) == before);

    CHECK_FALSE(mm6r::rules::arrowsExplode(combat, items, c));
    c.items[1].special = 3;
    CHECK(mm6r::rules::arrowsExplode(combat, items, c));
    c.items[1].flags |= mm6r::rules::kBroken;
    CHECK_FALSE(mm6r::rules::arrowsExplode(combat, items, c));
}

TEST_CASE("blasterShot: steady from Expert on, its level on the roll at Master, as the exe") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    const auto combat = mm6Combat();
    CHECK(combat.blaster.object == 590);
    auto c = paladin(rules, {{EquipmentSlot::MainHand, 6}});
    const auto shot = [&] { return mm6r::rules::blasterShot(rules, combat, items, c); };
    learn(rules, c, "blaster", 7, Mastery::Basic);
    REQUIRE(shot());
    CHECK_FALSE(shot()->steady);
    CHECK(shot()->bonus == 0);
    learn(rules, c, "blaster", 7, Mastery::Expert);
    CHECK(shot()->steady);
    CHECK(shot()->bonus == 0);
    learn(rules, c, "blaster", 7, Mastery::Master);
    CHECK(shot()->steady);
    CHECK(shot()->bonus == 7);
    c.items[0].flags |= mm6r::rules::kBroken;
    CHECK_FALSE(shot());
    CHECK_FALSE(
        mm6r::rules::blasterShot(rules, combat, items, paladin(rules, {{EquipmentSlot::MainHand, 1}})));
}

TEST_CASE("weaponPowers: those of both hands or the bow, an item's own and its special's, none broken") {
    const auto rules = mm6Rules();
    const auto combat = mm6Combat();
    CHECK(combat.drainPart == 5);
    auto c = paladin(
        rules, {{EquipmentSlot::MainHand, 415}, {EquipmentSlot::OffHand, 1}, {EquipmentSlot::Bow, 420}});
    c.items[0].special = 46;
    c.items[1].special = 16;
    const auto held = mm6r::rules::weaponPowers(combat, c, false);
    REQUIRE(held.size() == 3);
    CHECK(held[0].drains); // the other hand's first
    CHECK(held[1].element == "poison");
    CHECK(held[1].least == 20);
    CHECK(held[2].element == "fire");
    CHECK(held[2].least == 10);
    CHECK(held[2].most == 20);
    CHECK(held[1].resistance == 3);
    CHECK(held[2].resistance == 0);
    CHECK(combat.specialPowers.at(24).force);
    CHECK(combat.itemPowers.at(401).force);
    const auto shot = mm6r::rules::weaponPowers(combat, c, true);
    REQUIRE(shot.size() == 1);
    CHECK(shot[0].element == "electricity");
    c.items[0].flags |= mm6r::rules::kBroken;
    CHECK(mm6r::rules::weaponPowers(combat, c, false).size() == 1);
    // The fire SPCITEMS.TXT tells, not the exe's 1 to 5 and 16 to 18 (docs, deviations).
    CHECK(combat.specialPowers.at(10).most == 6);
    CHECK(combat.specialPowers.at(12).least == 3);
    CHECK(combat.specialPowers.at(12).most == 18);
}

TEST_CASE("arrowsOf and shotRecovery: two arrows at Master, the bow's recovery, as the exe") {
    const auto rules = mm6Rules();
    const auto items = testItems();
    const auto combat = mm6Combat();
    const auto ticks = [](int recovery) {
        return static_cast<int>(static_cast<float>(recovery) * 2.1333333f);
    };
    auto c =
        paladin(rules, {{EquipmentSlot::Bow, 3}, {EquipmentSlot::MainHand, 9}, {EquipmentSlot::Armor, 4}});
    learn(rules, c, "bow", 4, Mastery::Basic);
    CHECK(mm6r::rules::arrowsOf(rules, combat, c) == 1);
    // The bow 100 (not the knife in hand), the mail 20 at no mastery.
    CHECK(mm6r::rules::shotRecovery(rules, combat, items, c, collectEffects(rules, items, c, kYear)) ==
          ticks(100 + 20));
    // At Expert less the bow's level; at Master two arrows.
    learn(rules, c, "bow", 4, Mastery::Expert);
    CHECK(mm6r::rules::shotRecovery(rules, combat, items, c, collectEffects(rules, items, c, kYear)) ==
          ticks(100 + 20 - 4));
    learn(rules, c, "bow", 4, Mastery::Master);
    CHECK(mm6r::rules::arrowsOf(rules, combat, c) == 2);
}

TEST_CASE("drainBuff takes a spell point of the caster every so many minutes, none of a free one") {
    std::array<Character, 4> party{};
    party[1].spellPoints = 2;
    constexpr std::int64_t kPerMinute = 256;
    const mm6r::rules::Buff fly{.expires = 1'000'000, .power = 0, .mastery = 2, .caster = 2, .free = false};
    CHECK(mm6r::rules::casterKeepsUp(fly, party));
    // Within the same 5 minutes nothing; past the mark one.
    CHECK(mm6r::rules::drainBuff(fly, party, 10, 4 * kPerMinute, 5, kPerMinute));
    CHECK(party[1].spellPoints == 2);
    CHECK(mm6r::rules::drainBuff(fly, party, 4 * kPerMinute, 6 * kPerMinute, 5, kPerMinute));
    CHECK(party[1].spellPoints == 1);
    CHECK(mm6r::rules::drainBuff(fly, party, 6 * kPerMinute, 11 * kPerMinute, 5, kPerMinute));
    CHECK(party[1].spellPoints == 0);
    CHECK_FALSE(mm6r::rules::casterKeepsUp(fly, party));
    // Run out: 0, let go of.
    CHECK_FALSE(mm6r::rules::drainBuff(fly, party, 11 * kPerMinute, 16 * kPerMinute, 5, kPerMinute));
    CHECK(party[1].spellPoints == 0);
    mm6r::rules::Buff free = fly;
    free.free = true;
    CHECK(mm6r::rules::casterKeepsUp(free, party));
    CHECK(mm6r::rules::drainBuff(free, party, 0, 100 * kPerMinute, 5, kPerMinute));
    CHECK_FALSE(mm6r::rules::casterKeepsUp(mm6r::rules::Buff{}, party));
}

TEST_CASE("mayHoldLeft: a dagger from Expert, a sword from Master, as the exe") {
    const auto items = testItems();
    const auto loaded = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(loaded.ok());
    const auto& combat = loaded.value().combat;
    Character c;
    c.skills.resize(mm6Rules().skills.size());
    const auto at = [&c](std::string_view skill, Mastery mastery) {
        c.skills.at(static_cast<std::size_t>(mm6Rules().skillIndex(skill))) = {.level = 8,
                                                                               .mastery = mastery};
    };
    const auto may = [&](int item) {
        return mm6r::rules::mayHoldLeft(mm6Rules(), combat, c, *items.find(item));
    };
    at("dagger", Mastery::Basic);
    at("sword", Mastery::Expert);
    CHECK_FALSE(may(9));
    CHECK_FALSE(may(1));
    at("dagger", Mastery::Expert);
    at("sword", Mastery::Master);
    CHECK(may(9));
    CHECK(may(1));
    for (const auto* skill : {"staff", "mace", "spear", "shield"}) {
        at(skill, Mastery::Master);
    }
    CHECK_FALSE(may(10));
    CHECK_FALSE(may(11));
    CHECK_FALSE(may(2));
    CHECK_FALSE(may(5));
    CHECK_FALSE(may(7));
}
