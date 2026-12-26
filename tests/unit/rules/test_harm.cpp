#include "mm6r/data/item_table.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/harm.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <random>
#include <utility>
#include <vector>

using mm6r::rules::Character;
using mm6r::rules::CharacterItem;
using mm6r::rules::EquipmentSlot;
using mm6r::rules::HarmRules;
using mm6r::rules::PartyState;

namespace {

constexpr std::size_t kAsleep = 2;
constexpr std::size_t kParalyzed = 12;
constexpr std::size_t kUnconscious = 13;
constexpr std::size_t kDead = 14;
constexpr std::size_t kEradicated = 16;
constexpr std::int64_t kNow = 5000;

HarmRules mm6Harm() {
    auto rules = mm6r::rules::loadHarmRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

// A character wearing `item` in `slot`.
Character wearing(EquipmentSlot slot, CharacterItem item) {
    Character character;
    character.items.push_back(item);
    character.equipment.at(static_cast<std::size_t>(slot)) = 1;
    return character;
}

} // namespace

TEST_CASE("harm: the rules read from the exe") {
    const auto rules = mm6Harm();
    CHECK(rules.asleep == kAsleep);
    CHECK(rules.unconscious == kUnconscious);
    CHECK(rules.dead == kDead);
    CHECK(rules.eradicated == kEradicated);
    CHECK(rules.armorBreaksAt == -10);
    CHECK(rules.deathVideo == "losegame");
    CHECK(rules.deathSound == 998);
    CHECK(rules.deathDays == 7);
    CHECK(rules.deathAward == 82);
    CHECK(rules.deathHitPoints == 1);
    CHECK(rules.deathLosesGold);
    CHECK(rules.deathMap == "oute3.odm");
    CHECK(rules.deathAt == std::array<int, 3>{-9728, -11319, 160});
    CHECK(rules.deathYaw == 512);
    // All the gold lost; with Guardian Angel a quarter, half or all of it kept
    // by its mastery (the user's design).
    CHECK(goldAfterDeath(rules, 1000, 0) == 0);
    CHECK(goldAfterDeath(rules, 1000, 1) == 250);
    CHECK(goldAfterDeath(rules, 1000, 2) == 500);
    CHECK(goldAfterDeath(rules, 1000, 3) == 1000);
    CHECK(rules.itemMinutes == 5);
    CHECK(rules.specialsBelow == 135);
    CHECK(rules.drowningSeconds == 30);
    CHECK(rules.drowningPercent == 10);
}

TEST_CASE("harm: a missing field is an error") {
    CHECK_FALSE(mm6r::rules::parseHarmRules(R"({"harm": {"asleep": 2}})", "test").ok());
    CHECK_FALSE(mm6r::rules::parseHarmRules("[]", "test").ok());
}

TEST_CASE("harm: a burst hurts none dead, stoned or eradicated") {
    const auto rules = mm6Harm();
    Character character;
    CHECK(mm6r::rules::burstHurts(rules, character));
    character.conditions.at(15) = kNow;
    CHECK_FALSE(mm6r::rules::burstHurts(rules, character));
    character.conditions.at(15) = 0;
    character.conditions.at(kEradicated) = kNow;
    CHECK_FALSE(mm6r::rules::burstHurts(rules, character));
}

TEST_CASE("harm: an invulnerable party (--god) takes no harm") {
    auto rules = mm6Harm();
    rules.invulnerable = true;
    Character character;
    character.hitPoints = 5;
    // Hurt as far as its face and voice go, its hit points untouched.
    CHECK(mm6r::rules::harm(rules, character, 100, 10, kNow));
    CHECK(character.hitPoints == 5);
    CHECK(character.conditions.at(kDead) == 0);
}

TEST_CASE("harm: hurt below 1 a character falls unconscious, or dies past its endurance") {
    const auto rules = mm6Harm();
    Character character;
    character.hitPoints = 10;
    character.conditions.at(kAsleep) = 1;
    CHECK(harm(rules, character, 4, 5, kNow));
    CHECK(character.hitPoints == 6);
    CHECK(character.conditions.at(kAsleep) == 0); // woken
    CHECK(character.conditions.at(kUnconscious) == 0);

    CHECK(harm(rules, character, 8, 5, kNow)); // -2: -2 + 5 >= 1
    CHECK(character.conditions.at(kUnconscious) == kNow);
    CHECK(character.conditions.at(kDead) == 0);

    CHECK(harm(rules, character, 2, 5, kNow + 1));        // -4: -4 + 5 = 1
    CHECK(character.conditions.at(kUnconscious) == kNow); // kept from when it began
    CHECK(character.conditions.at(kDead) == 0);
    CHECK(harm(rules, character, 1, 5, kNow + 2)); // -5: 0
    CHECK(character.conditions.at(kDead) == kNow + 2);

    CHECK_FALSE(harm(rules, character, 0, 5, kNow)); // nothing changed
}

TEST_CASE("harm: hurt to -10 or killed, the armour breaks") {
    const auto rules = mm6Harm();
    auto character = wearing(EquipmentSlot::Armor, {.number = 70});
    character.hitPoints = 5;
    (void)harm(rules, character, 14, 100, kNow); // -9
    CHECK((character.items.at(0).flags & mm6r::rules::kBroken) == 0);
    (void)harm(rules, character, 1, 100, kNow); // -10
    CHECK((character.items.at(0).flags & mm6r::rules::kBroken) != 0);

    auto killed = wearing(EquipmentSlot::Armor, {.number = 70});
    killed.hitPoints = 1;
    (void)harm(rules, killed, 2, 0, kNow); // -1, dead
    CHECK(killed.conditions.at(kDead) == kNow);
    CHECK((killed.items.at(0).flags & mm6r::rules::kBroken) != 0);

    auto ring = wearing(EquipmentSlot::Ring1, {.number = 140});
    ring.hitPoints = 1;
    (void)harm(rules, ring, 20, 0, kNow);
    CHECK((ring.items.at(0).flags & mm6r::rules::kBroken) == 0); // only the armour
}

TEST_CASE("harm: every frame, below 1 unconscious, at minus the full hit points dead") {
    const auto rules = mm6Harm();
    Character character;
    character.hitPoints = 0;
    checkHitPoints(rules, character, 30, kNow);
    CHECK(character.conditions.at(kUnconscious) == kNow);
    CHECK(character.conditions.at(kDead) == 0);
    character.hitPoints = -30;
    checkHitPoints(rules, character, 30, kNow + 1);
    CHECK(character.conditions.at(kDead) == kNow + 1);
    character.hitPoints = 5; // healed some other way: unconsciousness is not taken here
    checkHitPoints(rules, character, 30, kNow + 2);
    CHECK(character.conditions.at(kUnconscious) == kNow);
}

TEST_CASE("harm: all four out, the first asleep wakes, else the party dies") {
    const auto rules = mm6Harm();
    std::array<Character, 4> party{};
    CHECK(wakeOrDie(rules, party) == PartyState::Fine);
    party.at(0).conditions.at(kDead) = 1;
    party.at(1).conditions.at(kParalyzed) = 1;
    party.at(2).conditions.at(kAsleep) = 1;
    party.at(3).conditions.at(kAsleep) = 1;
    CHECK(wakeOrDie(rules, party) == PartyState::Woke);
    CHECK(party.at(2).conditions.at(kAsleep) == 0);
    CHECK(party.at(3).conditions.at(kAsleep) == 1);
    CHECK(wakeOrDie(rules, party) == PartyState::Fine);
    party.at(2).conditions.at(kEradicated) = 1;
    party.at(3).conditions.at(kAsleep) = 0;
    party.at(3).conditions.at(kUnconscious) = 1;
    CHECK(wakeOrDie(rules, party) == PartyState::Died);

    party.at(0).hitPoints = -50;
    party.at(0).spellPoints = 7;
    raiseParty(rules, party);
    for (const auto& character : party) {
        CHECK(character.hitPoints == 1);
        CHECK(character.conditions == std::array<std::int64_t, mm6r::rules::kConditions>{});
    }
    CHECK(party.at(0).spellPoints == 7);
}

TEST_CASE("harm: the worn items that heal, give mana or drain") {
    const auto rules = mm6Harm();
    CHECK(wornEffects(rules, wearing(EquipmentSlot::Ring1, {.number = 134, .special = 37})).regeneration);
    CHECK(wornEffects(rules, wearing(EquipmentSlot::Ring1, {.number = 1, .special = 54})).regeneration);
    CHECK(wornEffects(rules, wearing(EquipmentSlot::Ring1, {.number = 407})).regeneration);
    CHECK(wornEffects(rules, wearing(EquipmentSlot::Ring1, {.number = 1, .special = 47})).mana);
    CHECK(wornEffects(rules, wearing(EquipmentSlot::Ring1, {.number = 415})).drain);
    // Specials only on items below the limit; a broken item does nothing.
    const auto above = wornEffects(rules, wearing(EquipmentSlot::Ring1, {.number = 135, .special = 37}));
    CHECK_FALSE(above.regeneration);
    const auto broken = wornEffects(
        rules, wearing(EquipmentSlot::Ring1, {.number = 1, .special = 37, .flags = mm6r::rules::kBroken}));
    CHECK_FALSE(broken.regeneration);
    CHECK_FALSE(wornEffects(rules, Character{}).regeneration);
}

TEST_CASE("harm: a worn item of Recovery makes the recovery pass half as fast again (read from the exe)") {
    const auto rules = mm6Harm();
    using mm6r::rules::recoveryRate;
    CHECK(recoveryRate(rules, wearing(EquipmentSlot::Ring1, {.number = 1, .special = 17})) == 150);
    // On an item of any number, as the exe looks at the special only.
    CHECK(recoveryRate(rules, wearing(EquipmentSlot::Ring1, {.number = 140, .special = 17})) == 150);
    CHECK(recoveryRate(rules, Character{}) == 100);
    // Pellinore by its description (the user's decision, deviations I17).
    CHECK(recoveryRate(rules, wearing(EquipmentSlot::Armor, {.number = 407})) == 150);
    const auto broken =
        wearing(EquipmentSlot::Ring1, {.number = 1, .special = 17, .flags = mm6r::rules::kBroken});
    CHECK(recoveryRate(rules, broken) == 100);
}

TEST_CASE("wornPowers: what each worn item does past the values, those that add nothing marked") {
    const auto rules = mm6Harm();
    const auto combat = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6").value().combat;
    const auto table =
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t1\tWeapon\tSword\t3d3\t2\r\n"
                                    "9\ti\tKnife\t1\tWeapon\tDagger\t2d4\t0\r\n",
                                    "ITEMS.TXT")
            .value();
    const auto items = mm6r::data::ItemTable::parse(table);
    using mm6r::rules::WornPower;
    Character c;
    const auto wear = [&](EquipmentSlot slot, CharacterItem item) {
        c.items.push_back(item);
        c.equipment.at(static_cast<std::size_t>(slot)) = static_cast<int>(c.items.size());
    };
    wear(EquipmentSlot::MainHand, {.number = 1, .special = 41}); // a swift sword, the slower
    wear(EquipmentSlot::OffHand, {.number = 9, .special = 59});  // a swift dagger
    wear(EquipmentSlot::Ring1, {.number = 134, .special = 37});  // regeneration
    wear(EquipmentSlot::Ring2, {.number = 1, .special = 54});    // regeneration again
    wear(EquipmentSlot::Ring3, {.number = 1, .special = 17});    // of Recovery
    wear(EquipmentSlot::Ring4, {.number = 1, .special = 17});    // of Recovery again
    const auto powers = mm6r::rules::wornPowers(rules, combat, items, c);
    const auto find = [&](WornPower::Kind kind, EquipmentSlot slot) {
        const auto found = std::ranges::find_if(
            powers, [&](const WornPower& p) { return p.kind == kind && p.slot == slot; });
        REQUIRE(found != powers.end());
        return *found;
    };
    // One of a kind does it; the others add nothing, the one that does named.
    CHECK(find(WornPower::Kind::Regeneration, EquipmentSlot::Ring1).counts);
    const auto again = find(WornPower::Kind::Regeneration, EquipmentSlot::Ring2);
    CHECK_FALSE(again.counts);
    CHECK(again.over == EquipmentSlot::Ring1);
    const auto recovery = find(WornPower::Kind::Recovery, EquipmentSlot::Ring3);
    CHECK(recovery.counts);
    CHECK(recovery.least == 50);
    CHECK_FALSE(find(WornPower::Kind::Recovery, EquipmentSlot::Ring4).counts);
    // Only the slower weapon's swiftness counts, as meleeRecovery takes it.
    const auto swift = find(WornPower::Kind::Swift, EquipmentSlot::MainHand);
    CHECK(swift.counts);
    CHECK(swift.least == 20);
    const auto quick = find(WornPower::Kind::Swift, EquipmentSlot::OffHand);
    CHECK_FALSE(quick.counts);
    CHECK(quick.over == EquipmentSlot::MainHand);

    // An element and a slaying, each of its weapon.
    Character f;
    f.items.push_back({.number = 1, .special = 4}); // of Cold: 3 to 4
    f.equipment.at(static_cast<std::size_t>(EquipmentSlot::MainHand)) = 1;
    f.items.push_back({.number = 9, .special = 39}); // slays 25 to 30
    f.equipment.at(static_cast<std::size_t>(EquipmentSlot::OffHand)) = 2;
    const auto fighting = mm6r::rules::wornPowers(rules, combat, items, f);
    const auto cold = std::ranges::find(fighting, WornPower::Kind::Element, &WornPower::kind);
    REQUIRE(cold != fighting.end());
    CHECK(cold->element == "cold");
    CHECK(cold->least == 3);
    CHECK(cold->most == 4);
    CHECK(cold->counts);
    const auto slays = std::ranges::find(fighting, WornPower::Kind::Slays, &WornPower::kind);
    REQUIRE(slays != fighting.end());
    CHECK(slays->slot == EquipmentSlot::OffHand);
    CHECK(slays->kinds.first == 25);
    CHECK(slays->kinds.last == 30);
    CHECK(slays->least == 2);
    // A broken one does nothing.
    f.items[0].flags = mm6r::rules::kBroken;
    CHECK(std::ranges::none_of(mm6r::rules::wornPowers(rules, combat, items, f),
                               [](const WornPower& p) { return p.slot == EquipmentSlot::MainHand; }));
}

TEST_CASE("harm: a step of the worn items") {
    const auto rules = mm6Harm();
    auto healed = wearing(EquipmentSlot::Ring1, {.number = 1, .special = 37});
    healed.hitPoints = 0;
    healed.conditions.at(kUnconscious) = 1;
    wornStep(rules, healed, 20, 10, 5, kNow);
    CHECK(healed.hitPoints == 1);
    CHECK(healed.conditions.at(kUnconscious) == 0);
    healed.hitPoints = 25; // above full: cut down to it
    wornStep(rules, healed, 20, 10, 5, kNow);
    CHECK(healed.hitPoints == 20);
    healed.conditions.at(kDead) = 1;
    healed.hitPoints = 3;
    wornStep(rules, healed, 20, 10, 5, kNow);
    CHECK(healed.hitPoints == 3); // the dead are not healed

    auto mana = wearing(EquipmentSlot::Ring1, {.number = 1, .special = 38});
    mana.spellPoints = 9;
    mana.conditions.at(kDead) = 1; // no condition counts
    wornStep(rules, mana, 20, 10, 5, kNow);
    CHECK(mana.spellPoints == 10);
    wornStep(rules, mana, 20, 10, 5, kNow);
    CHECK(mana.spellPoints == 10);

    auto drained = wearing(EquipmentSlot::Ring1, {.number = 415});
    drained.hitPoints = 0;
    wornStep(rules, drained, 20, 10, 3, kNow);
    CHECK(drained.hitPoints == -1);
    CHECK(drained.conditions.at(kUnconscious) == kNow);
    CHECK(drained.conditions.at(kDead) == 0);
    drained.hitPoints = -2;
    wornStep(rules, drained, 20, 10, 3, kNow + 1); // -3 + 3 < 1
    CHECK(drained.conditions.at(kDead) == kNow + 1);
}

TEST_CASE("harm: a hurt of a kind is halved by the resistance and Luck, at most four times") {
    const auto rules = mm6Harm();
    CHECK(rules.resistRoll == 30);
    CHECK(rules.resistHalvings == 4);
    std::mt19937 random(11);
    const std::array<int, 5> none{};
    // Without resistance or Luck the roll is below 30 always: all of it.
    CHECK(mm6r::rules::resistedDamage(rules, 5, 64, none, 0, random) == 64);
    // A kind nothing resists is taken whole whatever the resistance.
    const std::array<int, 5> great{1000000, 1000000, 1000000, 1000000, 1000000};
    CHECK(mm6r::rules::resistedDamage(rules, 9, 64, great, 1000, random) == 64);
    // A huge poison resistance (the fourth, as in saves) halves it four times.
    CHECK(mm6r::rules::resistedDamage(rules, 5, 64, great, 0, random) == 4);
    // Physical: no resistance, but Luck still rolls.
    CHECK(mm6r::rules::resistedDamage(rules, 6, 64, none, 1000000, random) == 4);
    // Over many rolls a middling resistance halves some and not others.
    const std::array<int, 5> some{0, 0, 0, 30, 0};
    int whole = 0;
    int halved = 0;
    for (int i = 0; i < 1000; ++i) {
        const int left = mm6r::rules::resistedDamage(rules, 5, 64, some, 0, random);
        whole += left == 64 ? 1 : 0;
        halved += left < 64 ? 1 : 0;
    }
    CHECK(whole > 300);
    CHECK(halved > 300);
}
