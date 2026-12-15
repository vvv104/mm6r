#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// Prices of shops, guilds, training halls and teachers (08): mechanics facts
// of the exe, measured in the original; the `trade`, `training` and
// `teachers` objects of a rules file such as rules/mm6.json. The multiplier
// of a house is its column of 2DEvents.txt.
struct TradeRules {
    // The discount of a character with the Merchant skill, in percent: `base`
    // + its level × `perLevel` of its mastery (Basic, Expert, Master); none
    // without the skill.
    int merchantBase = 0;
    std::array<int, 3> merchantPerLevel{};
    // The levels hired NPCs of a profession (npcprof.txt, by its number) add
    // to the Merchant skill of every character, each profession once; the
    // factor of Basic applies to one without the skill (read from the exe).
    std::vector<std::pair<std::uint32_t, int>> merchantHirelings;
    // A standard bonus of an item adds its strength × this to its value; a
    // special bonus's worth (SPCITEMS.TXT) up to `specialTimesUpTo` times the
    // value, a greater worth is added (read from the exe).
    int bonusValuePerStrength = 0;
    int specialTimesUpTo = 0;
    // A shop pays value / (its multiplier + `saleMultiplierAdd`) + value ×
    // the discount / 100; a general store that divided by
    // `generalStoreSaleDivisor`; never less than `minimumSale`.
    double saleMultiplierAdd = 0.0;
    int generalStoreSaleDivisor = 1;
    int minimumSale = 0;
    // Repairing costs value / (`repairFrom` - the multiplier) (read from the
    // exe; measured: 600, 150 and 60 for 133, 33 and 13 at an armor shop of 1.5).
    double repairFrom = 0.0;
    // Identifying costs the multiplier × `identifyPerMultiplier`.
    int identifyPerMultiplier = 0;
    // Merchant lowers the price of a service (repair, identifying, training)
    // never below the price / `serviceFloorDivisor`.
    int serviceFloorDivisor = 1;
    // Training from level L needs `trainingExperience` × L(L+1)/2 experience
    // in all and gives `skillPointsBase` + the new level / `skillPointsPerLevels`.
    // A journey costs this, by the type of its house (2DEvents.txt), × the
    // multiplier, less the discount never below a third; some houses take
    // the party for nothing (read from the exe).
    std::vector<std::pair<std::string, int>> journeyCosts;
    std::vector<std::uint32_t> freeJourneyHouses;
    std::int64_t trainingExperience = 0;
    // Training costs this, by the tier of the class, × the multiplier × the level.
    std::array<int, 3> trainingCostByTier{};
    // The level each hall trains up to, by house (read from the exe).
    std::map<std::uint32_t, int> hallMaximumLevels;
    int skillPointsBase = 0;
    int skillPointsPerLevels = 1;
    // Training lasts till the next `trainingDawn` o'clock and so many hours
    // more, whoever trains in one visit of a hall (read from the exe).
    int trainingDawn = 0;
    int trainingHoursMore = 0;
    // So long for each level more than anyone gained before in the visit, the
    // characters training at the same time (the user's choice, as the next
    // part of the series), else once a visit.
    bool trainingByLevel = false;
    // A teacher makes a skill Expert from this level on, for `expertCost` or
    // the gold of the skill (by its key) (read from the exe).
    int expertLevel = 0;
    int expertCost = 0;
    std::vector<std::pair<std::string, int>> expertCosts;
    // What a teacher asks of one to be made Master of a skill, and for how
    // much (read from the exe); a skill without one is never taught Master.
    struct MasterNeeds {
        int cost = 0;
        int level = 0;                    // of the skill, at least
        std::vector<std::string> classes; // the class at its tier is one of these,
        std::vector<std::size_t> awards;  // or it has one of these awards (none of both: no need)
        std::optional<std::pair<Statistic, int>> statistic; // as it is now, at least
        std::string carries;                                // an item of this skill (ITEMS.TXT)
        std::optional<int> reputationAtLeast;
        std::optional<int> reputationAtMost;
        std::int64_t partyExperienceThousands = 0; // the four's experience / 1000, at least
    };
    std::vector<std::pair<std::string, MasterNeeds>> masters;
    // The topics of teachers (npctopic.txt) the game answers itself: from
    // `firstTeacherTopic` on, two a skill of `teacherSkills` (Expert, Master).
    std::uint32_t firstTeacherTopic = 0;
    std::vector<std::string> teacherSkills;
    // Joining guilds (read from the exe): the topics from
    // `firstMembershipTopic` on, a guild each, offer it for its price of
    // `membershipPrices`; joining gives every character of the party the
    // award `firstMembershipAward` + the guild's place.
    std::uint32_t firstMembershipTopic = 0;
    int firstMembershipAward = 0;
    std::vector<int> membershipPrices;
    // What guilds teach (read from the exe): by house, its skills and, for a
    // guild whose kind has none (rules/shop.h), the award a character needs
    // to study there. A lesson costs `guildLessonCosts` by the type of the
    // house or else `guildLessonCost`, × the multiplier, less the discount
    // never below a third.
    struct GuildHouse {
        std::vector<std::string> skills;
        int award = 0;
    };
    std::map<std::uint32_t, GuildHouse> guildHouses;
    std::vector<std::pair<std::string, int>> guildLessonCosts;
    int guildLessonCost = 0;
};

// The Merchant discount of a character whose Merchant skill is `merchant`,
// with the hired NPCs of professions `hired`: none when its level and theirs
// add up to nothing.
[[nodiscard]] int merchantDiscount(const TradeRules& rules, SkillLevel merchant,
                                   std::span<const std::uint32_t> hired = {}) noexcept;

// The value of an item of `baseValue` (ITEMS.TXT) with a standard bonus of
// `bonusStrength` (0: none), else a special bonus of `specialWorth` (0: none).
[[nodiscard]] int itemValue(const TradeRules& rules, int baseValue, int bonusStrength,
                            int specialWorth = 0) noexcept;

// What a shop (or guild) of `multiplier` asks for an item of `value` from a
// character of `discount`: value × multiplier, rounded down, less the
// discount, rounded down, but never less than the value.
[[nodiscard]] int buyPrice(int value, double multiplier, int discount) noexcept;

// What a shop of `multiplier` pays for an item of `value`.
// value / (multiplier + 2), rounded down, + value × discount / 100, rounded
// down, never more than the value; a general store halves it; at least 1.
[[nodiscard]] int salePrice(const TradeRules& rules, int value, double multiplier, int discount,
                            bool generalStore) noexcept;
// What a shop of `multiplier` asks to repair an item of `value`, rounded down.
[[nodiscard]] int repairPrice(const TradeRules& rules, int value, double multiplier, int discount) noexcept;

// What a shop of `multiplier` asks a character of `discount` to identify an item.
[[nodiscard]] int identifyPrice(const TradeRules& rules, double multiplier, int discount) noexcept;

// A service's `price` less the Merchant `discount`, never below the price /
// `serviceFloorDivisor`; at least 1 (read from the exe).
[[nodiscard]] int servicePrice(const TradeRules& rules, int price, int discount) noexcept;

// What a journey from the house `number` of `type` and `multiplier` costs a
// character of `discount`; 0 for a house that offers none or takes nothing.
[[nodiscard]] int journeyPrice(const TradeRules& rules, std::string_view type, std::uint32_t number,
                               double multiplier, int discount) noexcept;

// What a hall of `multiplier` asks to train a character of class tier `tier`
// (0 to 2) and `discount` from `level`.
[[nodiscard]] int trainingCost(const TradeRules& rules, int tier, int level, double multiplier,
                               int discount) noexcept;

// The experience a character needs in all to train from `level`.
[[nodiscard]] std::int64_t experienceToTrain(const TradeRules& rules, int level) noexcept;

// The skill points a character gets for training to `newLevel`.
[[nodiscard]] int skillPointsForLevel(const TradeRules& rules, int newLevel) noexcept;

// What a teacher asks to make `skill` Expert; nullopt if not known.
[[nodiscard]] std::optional<int> expertCost(const TradeRules& rules, std::string_view skill) noexcept;

// The level the hall `house` trains up to; nullopt for a house not listed.
[[nodiscard]] std::optional<int> hallMaximumLevel(const TradeRules& rules, std::uint32_t house);

// What a hall offers a character: training to `level` for `cost`, or not
// yet (`missingExperience` more needed), or no more (at the hall's maximum);
// nothing to one who cannot act (the caller's to see, canAct).
struct TrainingOffer {
    enum class Kind : std::uint8_t { Train, NeedExperience, AtMaximum, NoCondition };
    Kind kind = Kind::Train;
    int level = 0;
    int cost = 0;
    std::int64_t missingExperience = 0;
};
[[nodiscard]] TrainingOffer trainingOffer(const TradeRules& rules, const Character& character,
                                          double multiplier, std::optional<int> maximumLevel, int discount);

// Trains `character` a level: its level and the skill points of the new one
// (the gold, hit and spell points are the caller's).
void train(const TradeRules& rules, Character& character);

// The minutes training begun at such a time takes, that brings the most
// levels one character gained in the visit from `before` to `after`.
[[nodiscard]] std::int64_t trainingMinutes(const TradeRules& rules, int hour, int minute, int before,
                                           int after) noexcept;

// Those minutes as they are told: days and hours, an hour begun counting whole.
struct TrainingSpan {
    std::int64_t days = 0;
    std::int64_t hours = 0;
};
[[nodiscard]] TrainingSpan trainingSpan(std::int64_t minutes) noexcept;
// Those minutes in whole days, a day begun counting whole, as an offer tells
// them (the user's design).
[[nodiscard]] std::int64_t trainingDays(std::int64_t minutes) noexcept;

// Everyone trained together (the user's design): each by the same number of
// levels, at most `most`, as many as everyone may.
struct PartyTraining {
    int levels = 0; // 0: not all may
    std::int64_t cost = 0;
};
// `discounts` are the characters' own (merchantDiscount).
[[nodiscard]] PartyTraining partyTraining(const TradeRules& rules, std::span<const Character> characters,
                                          double multiplier, std::optional<int> maximumLevel,
                                          std::span<const int> discounts, int most);

// What a teacher's topic teaches: a skill (its key) to a mastery.
struct TeacherTopic {
    std::string_view skill;
    Mastery mastery = Mastery::Expert;
};
[[nodiscard]] std::optional<TeacherTopic> teacherTopic(const TradeRules& rules, std::uint32_t event) noexcept;

// The guild topic `event` offers to join: its place (from 0), price and award.
struct MembershipTopic {
    std::size_t guild = 0;
    int price = 0;
    int award = 0;
};
[[nodiscard]] std::optional<MembershipTopic> membershipTopic(const TradeRules& rules,
                                                             std::uint32_t event) noexcept;

// What a teacher weighs of the one who asks to be taught.
struct TeacherAsker {
    SkillLevel skill;                     // the skill asked of
    std::string_view classKey;            // the class at its tier ("cavalier")
    std::span<const std::uint8_t> awards; // as saves keep them (Character::awards)
    Statistics statistics{};              // as they are now (collectEffects)
    std::vector<std::string> carried;     // the skills of the items it carries
    int reputation = 0;                   // the party's
    std::int64_t partyExperience = 0;     // the four's in all
};

// What a teacher answers: teaching for `cost`, or the skill unknown, its
// level or the rest of what Master needs missing, Expert needed first, the
// mastery had, or no such teaching.
struct TeacherOffer {
    enum class Kind : std::uint8_t { Teach, NoSkill, NotReady, NeedExpert, Already, NotKnown };
    Kind kind = Kind::NotKnown;
    int cost = 0;
};
[[nodiscard]] TeacherOffer teacherOffer(const TradeRules& rules, const TeacherAsker& asker,
                                        TeacherTopic topic);

// What a guild of `type` and `multiplier` asks a character of `discount`
// for a lesson (read from the exe).
[[nodiscard]] int guildLessonPrice(const TradeRules& rules, std::string_view type, double multiplier,
                                   int discount) noexcept;

// Reads `trade`, `training` and `teachers` from the text of a rules file;
// every field is required. `source` names the file in errors.
[[nodiscard]] core::Result<TradeRules> parseTradeRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
