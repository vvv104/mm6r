#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The seven statistics of a character, in the order of the exe.
enum class Statistic : std::uint8_t { Might, Intellect, Personality, Endurance, Accuracy, Speed, Luck };
inline constexpr std::size_t kStatistics = 7;
using Statistics = std::array<int, kStatistics>;

// The statistic of a rules file's key ("might"); nullopt if none.
[[nodiscard]] std::optional<Statistic> statisticOf(std::string_view key);
// The key of `statistic` in a rules file (`might`, ...).
[[nodiscard]] std::string_view statisticKey(Statistic statistic) noexcept;

// What a class can do with a skill (04): a mechanics fact of the exe.
enum class SkillAccess : std::uint8_t {
    None,    // never
    Start,   // every new character of the class has it
    Offered, // may be picked at the creation of the party
    Learned, // learned in the game only
};

// The mastery of a skill a character has; None: the character lacks it.
enum class Mastery : std::uint8_t { None, Basic, Expert, Master };

// The level and mastery of a skill of a character.
struct SkillLevel {
    int level = 0;
    Mastery mastery = Mastery::None;
};

// What a skill adds to the hit or spell points of a character: its level ×
// the points its class gets a level at its tier × `byMastery` of its
// mastery (Basic, Expert, Master); measured in the original (08).
struct ClassPointsBonus {
    enum class Target : std::uint8_t { None, HitPoints, SpellPoints };
    Target target = Target::None;
    std::array<int, 3> byMastery{};
};

// A skill of the rules; its name and description are the row
// `originalIndex` of SKILLDES.TXT.
struct SkillDef {
    enum class Category : std::uint8_t { Weapon, Armor, Magic, Misc };

    std::string key;
    std::uint16_t originalIndex = 0;
    Category category = Category::Misc;
    int nameText = 0; // its name in the character window (GLOBAL.TXT); 0 none
    ClassPointsBonus classPoints;
    // Per level of the skill, by mastery (Basic, Expert, Master): what a
    // weapon of the skill in hand adds to attack and to damage, and what a
    // worn item or weapon in hand of the skill adds to armor class (08).
    std::array<int, 3> attack{};
    std::array<int, 3> damage{};
    std::array<int, 3> armorClass{};
    bool ignoresMight = false; // Might adds nothing to the damage of its weapons
    bool shoots = false;       // its weapon in hand also shoots, in place of the bow
};

// A condition of a character, in the order of the saves; its percent of
// each statistic (by Statistic) while it is the main one.
struct ConditionDef {
    std::string key;
    std::array<int, kStatistics> statisticPercents{};
    int nameText = 0; // its name in GLOBAL.TXT; 0 none
};

// Bounds of what the character window shows (08); without them nothing is bounded.
struct CharacterLimits {
    std::optional<int> minimumDamage;      // each end of a damage range
    std::optional<int> minimumArmorClass;  // each column, the bonus in it (read from the exe)
    std::optional<int> minimumSpellPoints; // full spell points, items in them (read from the exe)
    std::optional<int> minimumHitPoints;   // full hit points, items in them (read from the exe)
    // Dice added to a weapon of the skill `extraDiceSkill` held with nothing
    // in the other hand (read from the exe: Spear).
    int extraDice = 0;
    std::string extraDiceSkill;
};

// What age does to the statistics (read from the exe, ADR-0013): below each
// of `bands` (years), the percent of each statistic's base, by Statistic.
struct AgeEffects {
    std::vector<int> bands;
    std::array<std::vector<int>, kStatistics> percents{}; // a percent per band, and one past the last

    [[nodiscard]] int percentOf(Statistic statistic, int age) const noexcept;
};

// What a bonus of a worn item adds (08): to a statistic, the full hit or
// spell points, the armor class, the level or a resistance; to both columns
// of the character window, after the percent of the main condition.
struct ItemEffect {
    enum class Target : std::uint8_t { Statistic, HitPoints, SpellPoints, ArmorClass, Level, Resistance };
    Target target = Target::Statistic;
    std::size_t index = 0; // the statistic (by Statistic) or the resistance (as in saves)
    int amount = 0;
};

// The effects of the bonuses of items, by their numbers in an item: a
// standard bonus b (row b of STDITEMS.TXT, 1 the first) adds the strength of
// the item to `standard[b - 1]` (whose amount is unused); a special bonus s
// (row s of SPCITEMS.TXT) adds each of `special[s - 1]`; an artifact adds
// each of `artifacts` of its number, and nothing else (some take away). A
// mechanics fact of the exe, measured in the original and read from it.
struct ItemBonusRules {
    std::vector<ItemEffect> standard;
    std::vector<std::vector<ItemEffect>> special;
    std::map<int, std::vector<ItemEffect>> artifacts;
};

// Points a class gets: `base` at level 0 and `perLevel[tier]` a level.
struct PointsDef {
    int base = 0;
    std::array<int, 3> perLevel{};
};

// A line of three classes (the class and its two promotions), in the
// order of the exe and of Class.txt, whose row of tier t is 1 + 3 × index + t.
struct ClassLineDef {
    std::string key;
    std::array<std::string, 3> tiers;
    PointsDef hitPoints;   // with the effect of Endurance
    PointsDef spellPoints; // with the sum of the effects of `spellStatistics`
    std::vector<Statistic> spellStatistics;
    Statistics startStatistics{};
    std::vector<SkillAccess> skills; // by the index of `CharacterRules::skills`
};

// The effect of a statistic: `effect` from `from` up to the next step.
struct StatisticStep {
    int from = 0;
    int effect = 0;
};

// What the spells on a character and on the party do while they last (08,
// read from the exe): the name of each slot of a character's spells
// (Character::buffs) and of the party's, in the exe's order. A name of a
// statistic or a resistance adds the spell's power to it as now; `attack`
// to the attack hand to hand and with missiles, `damage` to the damage hand
// to hand, `armorClass` to the armor class as now; `haste` takes
// `hasteRecovery` off the recovery after a blow or a spell, and ending sets
// the condition `hasteEnds`; any other name is a slot the game looks up.
struct BuffRules {
    std::vector<std::string> character;
    std::vector<std::string> party;
    int hasteRecovery = 0;
    std::optional<std::size_t> hasteEnds; // index of CharacterRules::conditions
    // Guardian Angel on the party as it dies: it comes back with this percent
    // of its full hit points, by the spell's mastery (Basic, Expert, Master).
    std::array<int, 3> guardianPercent{};
    // The spells a card lists, in the exe's order: the name (GLOBAL.TXT
    // `text`) of the first of `slots` on, with its time left; of a
    // character (its portrait's card) and of the party.
    struct Listed {
        int text = 0;
        std::vector<std::size_t> slots;
    };
    std::vector<Listed> characterList;
    std::vector<Listed> partyList;
    // The picture shown while a spell is on (a group of dsft.bin, read from
    // the exe), by the slot's name: on a character's face, of the party.
    std::map<std::string, std::string, std::less<>> characterPictures;
    std::map<std::string, std::string, std::less<>> partyPictures;
    // The party's pictures drawn on the exe's marble, shown with it cut off:
    // the spread of the colours of the marble there (core::clearGround; the
    // glow of the fire tints it).
    std::map<std::string, int, std::less<>> onMarble;
    // The party's spells that take a spell point of their caster every so
    // many minutes while used (read from the exe): Fly in the air, Water
    // Walk on water.
    std::map<std::string, int, std::less<>> drainMinutes;
    // Wizard Eye's map (read from the exe, FUN_00437220): the monsters the
    // party has been near and the dead from Basic, what lies and flies from
    // `wizardEyeObjects` on, indoors the outlines of faces clicked for an
    // event from `wizardEyeEvents` on (masteries; 0 never).
    int wizardEyeObjects = 0;
    int wizardEyeEvents = 0;

    // The index of the slot `name` of a character's spells, or with `party`
    // of the party's; nullopt if none.
    [[nodiscard]] std::optional<std::size_t> slot(std::string_view name, bool party = false) const;
};

struct CharacterRules {
    std::vector<SkillDef> skills;       // by originalIndex
    int maxSkillLevel = 0;              // skill points raise a skill no higher
    std::vector<ClassLineDef> classes;  // in the order of the exe
    std::vector<StatisticStep> effects; // by `from`, highest first, the last from 0
    std::vector<ConditionDef> conditions;
    std::vector<std::size_t> conditionPriority; // indices of `conditions`, the one shown first
    std::vector<std::size_t> conditionsUnable;  // indices of `conditions` under which one cannot act
    int goodConditionText = 0;                  // the name of no condition in GLOBAL.TXT
    CharacterLimits limits;
    AgeEffects age;
    ItemBonusRules itemBonuses;
    BuffRules buffs;

    // The main condition among those `active` (by index of `conditions`):
    // the first of `conditionPriority` that is; nullopt if none.
    [[nodiscard]] std::optional<std::size_t> mainCondition(std::span<const bool> active) const;
    // Whether a character with the conditions `active` can act: none of
    // `conditionsUnable` is.
    [[nodiscard]] bool canAct(std::span<const bool> active) const;

    // The effect of a statistic of `value`; below every step, that of the last.
    [[nodiscard]] int effectOf(int value) const noexcept;
    // The values with the effect of `value`: from, and to (nullopt above the top step).
    [[nodiscard]] std::pair<int, std::optional<int>> effectRange(int value) const noexcept;
    [[nodiscard]] const ClassLineDef* findClass(std::string_view key) const noexcept;
    // The index of the skill `key` in `skills`, or -1.
    [[nodiscard]] int skillIndex(std::string_view key) const noexcept;
    [[nodiscard]] SkillAccess access(const ClassLineDef& line, std::string_view skill) const noexcept;

    // Full hit and spell points of a character of `line` at `tier` and
    // `level` with `statistics` and the skills `known` (by the index of `skills`; may
    // be shorter) (08), before items and spells.
    [[nodiscard]] int hitPoints(const ClassLineDef& line, int tier, int level, const Statistics& statistics,
                                std::span<const SkillLevel> known = {}) const;
    [[nodiscard]] int spellPoints(const ClassLineDef& line, int tier, int level, const Statistics& statistics,
                                  std::span<const SkillLevel> known = {}) const;

private:
    // What the skills of `known` with `target` add to `points` at `tier`.
    [[nodiscard]] int skillPoints(const PointsDef& points, ClassPointsBonus::Target target, int tier,
                                  std::span<const SkillLevel> known) const;
};

// Reads `skills` (each may have `classPoints`, `attack`, `damage` and
// `armorClass`), `classes`, `statisticEffects`, `conditions`,
// `conditionPriority`, `characterLimits`, `itemBonuses` and `buffs` from the text of a rules file
// (04). `source` names the file in errors.
[[nodiscard]] core::Result<CharacterRules> parseCharacterRules(std::string_view json,
                                                               std::string_view source);

[[nodiscard]] core::Result<CharacterRules> loadCharacterRules(const std::filesystem::path& file);

} // namespace mm6r::rules
