#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The seven statistics of a character, in the order of the exe.
enum class Statistic : std::uint8_t { Might, Intellect, Personality, Endurance, Accuracy, Speed, Luck };
inline constexpr std::size_t kStatistics = 7;
using Statistics = std::array<int, kStatistics>;

// What a class can do with a skill (04): a mechanics fact of the exe.
enum class SkillAccess : std::uint8_t {
    None,    // never
    Start,   // every new character of the class has it
    Offered, // may be picked at the creation of the party
    Learned, // learned in the game only
};

// A skill of the rules; its name and description are the row
// `originalIndex` of SKILLDES.TXT.
struct SkillDef {
    std::string key;
    std::uint16_t originalIndex = 0;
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

struct CharacterRules {
    std::vector<SkillDef> skills;       // by originalIndex
    std::vector<ClassLineDef> classes;  // in the order of the exe
    std::vector<StatisticStep> effects; // by `from`, highest first, the last from 0

    // The effect of a statistic of `value`; below every step, that of the last.
    [[nodiscard]] int effectOf(int value) const noexcept;
    [[nodiscard]] const ClassLineDef* findClass(std::string_view key) const noexcept;
    // The index of the skill `key` in `skills`, or -1.
    [[nodiscard]] int skillIndex(std::string_view key) const noexcept;
    [[nodiscard]] SkillAccess access(const ClassLineDef& line, std::string_view skill) const noexcept;

    // Full hit and spell points of a character of `line` at `tier` and
    // `level` with `statistics` (08), before skills and items.
    [[nodiscard]] int hitPoints(const ClassLineDef& line, int tier, int level,
                                const Statistics& statistics) const;
    [[nodiscard]] int spellPoints(const ClassLineDef& line, int tier, int level,
                                  const Statistics& statistics) const;
};

// Reads `skills`, `classes` and `statisticEffects` from the text of a rules
// file (04). `source` names the file in errors.
[[nodiscard]] core::Result<CharacterRules> parseCharacterRules(std::string_view json,
                                                               std::string_view source);

[[nodiscard]] core::Result<CharacterRules> loadCharacterRules(const std::filesystem::path& file);

} // namespace mm6r::rules
