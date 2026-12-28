#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/combat.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {
class ItemTable;
struct Item;
struct SavedBuff;
struct SavedCharacter;
struct SavedItem;
} // namespace mm6r::data

namespace mm6r::rules {

// Where an item is worn (the order of the equipment of a save, 03).
enum class EquipmentSlot : std::uint8_t {
    OffHand,
    MainHand,
    Bow,
    Armor,
    Helm,
    Belt,
    Cloak,
    Gauntlets,
    Boots,
    Amulet,
    Ring1,
    Ring2,
    Ring3,
    Ring4,
    Ring5,
    Ring6,
};
inline constexpr std::size_t kEquipmentSlots = 16;

// An item a character carries.
struct CharacterItem {
    std::int32_t number = 0; // in ITEMS.TXT; 0 none
    std::int32_t bonus = 0;
    std::int32_t bonusStrength = 0;
    std::int32_t special = 0;
    std::int32_t charges = 0;
    std::uint32_t flags = 0;     // kIdentified, kBroken
    std::uint8_t maxCharges = 0; // of a wand, when it was full (as saves keep it)
};
// The flags of an item (measured: a broken one shows red and sells for the least).
inline constexpr std::uint32_t kIdentified = 1U;
inline constexpr std::uint32_t kBroken = 2U;

// A spell on a character or on the party while it lasts (08, the exe's
// record): it ends once the clock is past `expires`.
struct Buff {
    std::int64_t expires = 0; // GameClock ticks; 0 none
    int power = 0;
    int mastery = 0;   // 1 Basic, 2 Expert, 3 Master
    int caster = 0;    // the caster's place + 1; 0 none
    bool free = false; // given by a hireling: nothing spent on it
    [[nodiscard]] bool active() const noexcept { return expires != 0; }
};
inline constexpr std::size_t kBuffs = 16;
using Buffs = std::array<Buff, kBuffs>;

// Puts `buff` in `slot`, unless the one there lasts longer (read from the
// exe: only when each ends is weighed).
void putBuff(Buff& slot, const Buff& buff) noexcept;

// The conditions of a character, in the order of the saves and the exe.
inline constexpr std::size_t kConditions = 17;
// The items a character can carry (the entries of a save, 03).
inline constexpr std::size_t kItemSlots = 138;

// A character of the party (08): what is kept; what follows from it is
// `collectEffects`.
struct Character {
    std::string name;
    std::uint8_t face = 0;
    std::uint8_t sex = 0;
    std::size_t classLine = 0; // index of CharacterRules::classes
    int tier = 0;              // 0, 1 or 2
    Statistics statistics{};   // the base, by Statistic
    Statistics statisticBonuses{};
    int level = 1;
    int levelBonus = 0;
    int armorClassBonus = 0;
    int ageBonus = 0;
    std::int64_t experience = 0;
    int birthYear = 0;
    int skillPoints = 0;
    std::vector<SkillLevel> skills;   // by the index of CharacterRules::skills
    std::vector<std::uint8_t> spells; // 1 for each spell known, by its number - 1
    // The school the spellbook is open at (a save's; read from the exe); none:
    // the first the character has, where the exe opens it in a new game.
    std::optional<std::size_t> spellbookSchool;
    // The spells cast with a key, by number, 0 none: the quick spell (a
    // save's) and the attack spell, cast instead of a blow (the user's
    // choice after GrayFace's patch; in mm6r.json of a save).
    int quickSpell = 0;
    int attackSpell = 0;
    // How many times today it cast each spell that may be cast only so many
    // times a day (CastingRules::perDay; read from the exe: they are counted
    // again each day at the hour without rest is, 3:00).
    std::map<int, int> castsToday;
    std::array<std::uint8_t, 64> awards{}; // as saves keep them (data::SavedCharacter::hasAward)
    [[nodiscard]] bool hasAward(std::size_t award) const noexcept {
        return award / 8 < awards.size() && (awards[award / 8] & (0x80U >> (award % 8))) != 0;
    }
    void giveAward(std::size_t award) noexcept {
        if (award / 8 < awards.size()) {
            awards[award / 8] = static_cast<std::uint8_t>(awards[award / 8] | (0x80U >> (award % 8)));
        }
    }
    void takeAward(std::size_t award) noexcept {
        if (award / 8 < awards.size()) {
            awards[award / 8] = static_cast<std::uint8_t>(awards[award / 8] & ~(0x80U >> (award % 8)));
        }
    }
    std::vector<CharacterItem> items;          // what `inventory` and `equipment` name, by index + 1
    std::array<std::int32_t, 126> inventory{}; // the bag, 14 × 9 cells (03)
    std::array<std::int32_t, kEquipmentSlots> equipment{}; // index + 1 of `items`, 0 none
    std::array<int, 5> resistances{}; // fire, cold, electricity, poison, magic (as in saves)
    std::array<int, 5> resistanceBonuses{};
    std::array<std::int64_t, kConditions> conditions{}; // when each began; 0 none
    Buffs buffs{}; // the spells on it, by the slots of BuffRules::character
    // The bits events set on the character (data::EvtVariable::CharacterBits:
    // a fountain drunk from).
    std::set<std::int32_t> eventBits;
    // The essences drunk, each once (rules/potions.h), by their order in ITEMS.TXT.
    std::array<bool, 7> essences{};
    int hitPoints = 0;   // current
    int spellPoints = 0; // current
    int recovery = 0;    // ticks before it can act again after an attack (08)
    // The beacons Lloyd's Beacon set (CastingRules::LloydsBeacon), as many
    // as saves keep: when it fades (game ticks), the map (its file), where
    // the party stood (map units) and faced (radians), and the picture of
    // the view then.
    struct Beacon {
        std::int64_t expires = 0;
        std::string map;
        std::array<float, 3> at{};
        float yaw = 0.0f;
        core::Image picture;
    };
    static constexpr std::size_t kBeacons = 5;
    std::array<std::optional<Beacon>, kBeacons> beacons;

    // The item worn in `slot`, or null.
    [[nodiscard]] const CharacterItem* equipped(EquipmentSlot slot) const noexcept;
};

// A range of damage.
struct DamageRange {
    int minimum = 0;
    int maximum = 0;
};

// What the character window of the original shows, each as now and as at
// base (08): the statistics, level and armor class as now include the
// bonuses and the main condition, the base ones do not.
struct EffectSummary {
    std::optional<std::size_t> condition; // the main condition; nullopt: good
    Statistics statistics{};
    Statistics baseStatistics{};
    int level = 0;
    int baseLevel = 0;
    int fullHitPoints = 0;
    int fullSpellPoints = 0;
    int armorClass = 0;
    int baseArmorClass = 0;
    int attack = 0;
    DamageRange damage;
    int shoot = 0;
    std::optional<DamageRange> shootDamage; // nullopt: nothing to shoot with
    std::array<int, 5> resistances{};
    std::array<int, 5> baseResistances{};
};

// What the party's hirelings add to every character (read from the exe,
// rules/hirelings.h): to the level of a weapon's skill for its attack and
// damage, to the level of a skill for the armor class it gives, to Luck and to the resistances to
// the four elements as now.
struct PartyBonuses {
    int weaponSkills = 0;
    int armorSkills = 0;
    int luck = 0;
    int elementResistances = 0;
    // To the level of Perception (Scout, Psychic), and percent more of the
    // experience a character gets (Scholar; by their words in npcprof.txt,
    // the user's decision; Teacher and Instructor as the exe).
    int perception = 0;
    int experience = 0;
    // What the spells on the party add to each resistance as now (fire,
    // cold, electricity, poison, magic): partyBuffBonuses.
    std::array<int, 5> spellResistances{};
};

// Adds to `bonuses` what the spells on the party (`buffs`, by the slots of
// BuffRules::party) give every character.
void partyBuffBonuses(const CharacterRules& rules, const Buffs& buffs, PartyBonuses& bonuses);

// Ends the spells on `party` and on its characters that are past `now`
// (read from the exe, FUN_004880A0): haste ended sets BuffRules::hasteEnds.
// So do those their caster holds up (BuffRules::drainMinutes: Fly, Water
// Walk) as soon as the caster cannot act, unless given free.
void expireBuffs(const CharacterRules& rules, std::span<Character> party, Buffs& partyBuffs,
                 std::int64_t now);

// Whether the caster of `buff` (a spell on the party) can keep it up: one
// given free, or a caster with spell points (read from the exe).
[[nodiscard]] bool casterKeepsUp(const Buff& buff, std::span<const Character> party);

// Takes a spell point from the caster of `buff` for each `everyMinutes` the
// clock went past from `from` to `to` (ticks, `ticksPerMinute`), nothing of
// one given free (read from the exe). Returns false when the caster ran out:
// their points are then 0 (the exe's), and the spell is let go of.
[[nodiscard]] bool drainBuff(const Buff& buff, std::span<Character> party, std::int64_t from, std::int64_t to,
                             int everyMinutes, std::int64_t ticksPerMinute);

// Whether haste is on `character`.
[[nodiscard]] bool hasted(const CharacterRules& rules, const Character& character);

// The power of the spell in the slot `name` of `character`; 0 if none is on.
[[nodiscard]] int buffPower(const CharacterRules& rules, const Character& character, std::string_view name);

// Everything that follows from `character` under `rules`, with the items
// of `items` (ITEMS.TXT), in the game's `year` (its age weighs on its
// statistics; read from the exe), with what the hirelings add (`party`). A
// broken item gives nothing.
[[nodiscard]] EffectSummary collectEffects(const CharacterRules& rules, const data::ItemTable& items,
                                           const Character& character, int year,
                                           const PartyBonuses& party = {});

// One part of a value the character window shows, where it comes from and
// how much it adds, as collectEffects counts it (06, the user's design).
struct Modifier {
    enum class Source : std::uint8_t {
        Base,      // the character's own
        Age,       // the base by the percent of the age
        Condition, // the base by the percent of the main condition, `condition`
        Bonus,     // what potions and events add for a while
        Item,      // an item worn in `slot`
        Skill,     // the skill `key` of the item in `slot`
        Statistic, // the effect of `statistic`
        Spell,     // the spell `key` of BuffRules, on the character or the party
        Hirelings, // what the party's hirelings add
        Class,     // the class at the character's level, `each` a level
        Least,     // raised to the rules' least
    };
    Source source = Source::Base;
    std::optional<EquipmentSlot> slot{};
    std::optional<std::size_t> condition{};
    std::optional<Statistic> statistic{};
    std::string key{};
    int amount = 0;
    int amountMax = 0; // the most of a damage; else as `amount`
    int each = 0;      // of hit or spell points: the points a level gives (Class, Statistic, Skill)
    int value = 0;     // of hit or spell points: the statistic (Statistic), the skill's level (Skill)
};

// The values the character window shows that `modifiersOf` takes apart:
// `index` a statistic (by Statistic) or a resistance (as EffectSummary).
enum class ModifiedValue : std::uint8_t {
    Statistic,
    Resistance,
    HitPoints,
    SpellPoints,
    ArmorClass,
    Level,
    Attack,
    Damage,
    Shoot,
    ShootDamage,
};

// The parts of a value of collectEffects, adding up to it (its present
// column); none of a value there is not (nothing to shoot with).
[[nodiscard]] std::vector<Modifier> modifiersOf(const CharacterRules& rules, const data::ItemTable& items,
                                                const Character& character, int year,
                                                const PartyBonuses& party, ModifiedValue what,
                                                std::size_t index = 0);

// Whether `character` can act under `rules` (no condition that keeps it
// from acting; recovery after an attack is `ready`).
[[nodiscard]] bool canAct(const Character& character, const CharacterRules& rules);

// Whether `character` can act and is not recovering from an attack.
[[nodiscard]] bool ready(const Character& character, const CharacterRules& rules);

// Who acts next, as the exe (FUN_00487780): the first, left to right, who
// is ready and has not acted this round (`acted`, by character, kept between
// calls: those who cannot act count as having acted, and when all have, a
// round begins anew); the one picked so is marked. With none such, of those
// ready the one with the highest bonus to `tie` (the first of equals); none
// when none is ready.
[[nodiscard]] std::optional<std::size_t> nextToAct(std::span<const Character> characters,
                                                   const CharacterRules& rules, Statistic tie,
                                                   std::vector<bool>& acted);

// The next of `characters` after `from` that is ready, as nextAble; nullopt if none is.
[[nodiscard]] std::optional<std::size_t> nextReady(std::span<const Character> characters,
                                                   const CharacterRules& rules, std::size_t from,
                                                   int direction = 1);

// The damage of a blow of `character` hand to hand, rolled (read from the
// exe): the dice of the weapon in the main hand and of one in the other,
// each with its bonus and the extra dice and the chance of many times the
// damage of `combat`, and what its weapon's skill and Might add as the
// character window shows them (`effects`, of collectEffects); halved
// with the weak condition; at least the rules' least damage. A weapon that
// slays the monster's kind `against` (MONSTERS.TXT's number) does many times
// its own (CombatRules::slayTimes). A monster's resistance is not taken off.
[[nodiscard]] int meleeDamage(const CharacterRules& rules, const CombatRules& combat,
                              const data::ItemTable& items, const Character& character,
                              const EffectSummary& effects, const PartyBonuses& party, const Random& random,
                              int against = 0);

// Whether `character` may hold `item` in the left hand (CombatRules::leftHand):
// a weapon of one hand, its skill known well enough.
[[nodiscard]] bool mayHoldLeft(const CharacterRules& rules, const CombatRules& combat,
                               const Character& character, const data::Item& item);

// The recovery of `character` after a blow hand to hand, in ticks (read from
// the exe; CombatRules).
[[nodiscard]] int meleeRecovery(const CharacterRules& rules, const CombatRules& combat,
                                const data::ItemTable& items, const Character& character,
                                const EffectSummary& effects);

// Whether `character` has a bow to shoot with (one not broken in its bow's place).
[[nodiscard]] bool hasBow(const data::ItemTable& items, const Character& character);

// How the blaster in `character`'s main hand shoots (CombatRules::Blaster):
// `steady` at any distance, `bonus` more on the roll; nullopt without one.
struct BlasterShot {
    bool steady = false;
    int bonus = 0;
};
[[nodiscard]] std::optional<BlasterShot> blasterShot(const CharacterRules& rules, const CombatRules& combat,
                                                     const data::ItemTable& items,
                                                     const Character& character);

// The skill (ITEMS.TXT's, "Sword" ... "Club") of the item, not broken, in
// `character`'s main hand; empty without one.
[[nodiscard]] std::string_view mainHandSkill(const data::ItemTable& items, const Character& character);

// The damage of an arrow of `character`'s bow, rolled (read from the exe):
// the bow's dice and bonus alone, halved with the weak condition of
// `combat`, many times them `against` a kind it slays; 0 without a bow. A
// monster's resistance is not taken off.
[[nodiscard]] int arrowDamage(const CombatRules& combat, const data::ItemTable& items,
                              const Character& character, const Random& random, int against = 0);

// The hand whose weapon sets the recovery of a blow (meleeRecovery): the
// main hand's, the other's if slower; nullopt with neither.
[[nodiscard]] std::optional<EquipmentSlot>
slowestWeapon(const CombatRules& combat, const data::ItemTable& items, const Character& character);

// Whether the arrows of `character`'s bow explode (CombatRules::explosion).
[[nodiscard]] bool arrowsExplode(const CombatRules& combat, const data::ItemTable& items,
                                 const Character& character);

// The powers of the weapons `character` strikes with (read from the exe):
// those of what is in its hands, the other hand's first, or with `bow` its
// bow's; of each, its own (CombatRules::itemPowers), then its special
// bonus's. None of a broken one.
[[nodiscard]] std::vector<WeaponPower> weaponPowers(const CombatRules& combat, const Character& character,
                                                    bool bow);

// How a blow of `character` stuns (CombatRules::Stun): not at all without a
// whole weapon of its skills in the main hand, held at its mastery.
[[nodiscard]] WeaponStun weaponStun(const CharacterRules& rules, const CombatRules& combat,
                                    const data::ItemTable& items, const Character& character);

// How many arrows a shot of `character` lets fly (CombatRules::moreArrows).
[[nodiscard]] int arrowsOf(const CharacterRules& rules, const CombatRules& combat,
                           const Character& character);

// The recovery of `character` after a shot of its bow, in ticks (read from
// the exe): as meleeRecovery with the bow for the weapons in hand.
[[nodiscard]] int shotRecovery(const CharacterRules& rules, const CombatRules& combat,
                               const data::ItemTable& items, const Character& character,
                               const EffectSummary& effects);

// Whether `character` may learn the skill `key` (read from the exe): its
// class can have it and it has it not yet.
[[nodiscard]] bool canLearn(const Character& character, const CharacterRules& rules, std::string_view key);

// Whether `character` has the skill to wear `item` (read from the exe): an
// item whose skill group names a skill of `rules` needs it; others (Club,
// Misc) need none.
// Raising a skill (an index of CharacterRules::skills) by a level with skill
// points, as many as the new level (read from the exe).
enum class SkillRaise : std::uint8_t {
    Can,
    Most,     // as high as it goes
    NoPoints, // too few
    NotKnown,
};
[[nodiscard]] int skillRaiseCost(const Character& character, std::size_t skill);
[[nodiscard]] SkillRaise canRaiseSkill(const Character& character, const CharacterRules& rules,
                                       std::size_t skill);
// Raises it and takes the points if it can.
SkillRaise raiseSkill(Character& character, const CharacterRules& rules, std::size_t skill);

[[nodiscard]] bool hasSkillFor(const Character& character, const CharacterRules& rules,
                               const data::Item& item);

// The next of `characters` after `from`, left to right and round again to
// the leftmost (right to left with `direction` below 0), that can act;
// `from` itself if no other can and it can; nullopt if none can.
[[nodiscard]] std::optional<std::size_t> nextAble(std::span<const Character> characters,
                                                  const CharacterRules& rules, std::size_t from,
                                                  int direction = 1);

// The age of `character` in `year`, without and with its bonus.
[[nodiscard]] int baseAge(const Character& character, int year) noexcept;
[[nodiscard]] int age(const Character& character, int year) noexcept;

// `character` as a save of the original keeps it, the other way round from
// importCharacter: what it does not know is as in `before`, the character of
// the save it came from (an empty one for a character made here), what a
// save's number cannot hold is cut to the most it can. Fails on more items
// than a save has places for.
[[nodiscard]] core::Result<data::SavedCharacter>
exportCharacter(const Character& character, const CharacterRules& rules, const data::SavedCharacter& before);
// A spell on a character or the party as a save keeps it.
[[nodiscard]] data::SavedBuff exportBuff(const Buff& buff, const data::SavedBuff& before) noexcept;

// An item as a save keeps it; what we do not know of it is as in `before`.
[[nodiscard]] data::SavedItem exportItem(const CharacterItem& item, data::SavedItem before) noexcept;
[[nodiscard]] CharacterItem importItem(const data::SavedItem& item) noexcept;

// A character of a save of the original (03), under `rules`.
[[nodiscard]] core::Result<Character> importCharacter(const data::SavedCharacter& saved,
                                                      const CharacterRules& rules);

} // namespace mm6r::rules
