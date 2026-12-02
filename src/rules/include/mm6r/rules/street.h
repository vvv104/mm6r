#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// The people of the street (`street` of rules/mm6.json, read from the exe,
// ADR-0013): who they are made of, when they talk and what moves them.
struct StreetRules {
    // The monsters made people: those whose family, (kind - 1) / kindsPerFamily
    // of dmonlist.bin, is one of `families`.
    std::vector<int> families;
    int kindsPerFamily = 3;
    std::map<int, int> sexOfKind;            // 0 a man, 1 a woman; kinds not named are men
    std::vector<std::uint32_t> menPortraits; // NPC<n> of icons.lod, one picked at random
    std::vector<std::uint32_t> womenPortraits;
    // Their reputation: the first band whose roll (1 to 100) reaches it.
    std::vector<std::pair<int, int>> reputations; // {highest roll, reputation}
    // The party's fame, its characters' experience over this; one of the
    // street talks only to a party of more fame than theirs (0).
    int fameDivisor = 1000;
    // A reputation from this, of the same sign as theirs, greets them otherwise.
    int greatReputation = 1000;
    // Diplomacy: the skill's level and what hirelings add, times the mastery's
    // factor (none and Normal the first).
    std::map<std::uint32_t, int> diplomacyOfProfession;
    std::array<int, 3> diplomacyFactor{2, 3, 4};
    // The reputation hirelings add to the party's.
    std::map<std::uint32_t, int> reputationOfProfession;
    // What begging, bribing and threatening take off the reputation, less
    // the diplomacy, not below 0.
    int begLoss = 10;
    int bribeLoss = 20;
    int threatLoss = 50;
    // A bribe: (100 - diplomacy) x (the bribes paid + 1) x bribeGold / 100,
    // at least bribeLeast.
    int bribeGold = 50;
    int bribeLeast = 10;
    // The awards a person heard of (%08), by number of Awards.txt.
    std::vector<int> deeds;
    // The rows of GLOBAL.TXT of the words of the greetings.
    struct Words {
        int his = 0, her = 0, sir = 0, sirTitle = 0, lady = 0, lord = 0, ladyTitle = 0;
        int brother = 0, sister = 0, daughter = 0;
        int morning = 0, day = 0, evening = 0;
        // The reputation's word: the first band it reaches, from the highest.
        std::vector<std::pair<int, int>> reputations; // {least reputation, row}
        int noDeed = 0;                               // npctext.txt's row without a deed
    } words;
};

// Whether a monster of `kind` (dmonlist.bin, from 1) is one of the street.
[[nodiscard]] bool isStreetKind(const StreetRules& rules, int kind) noexcept;

// One of the street as made when a map loads (read from the exe): a name of
// their sex, a portrait, a reputation and a profession by its chance.
struct StreetMaking {
    int sex = 0;
    std::string name;
    std::uint32_t picture = 0;
    int reputation = 0;
    std::uint32_t profession = 0;
};
[[nodiscard]] StreetMaking makeStreetPerson(const StreetRules& rules, int kind,
                                            std::span<const std::string> men,
                                            std::span<const std::string> women,
                                            std::span<const std::pair<std::uint32_t, int>> chances,
                                            std::mt19937& random);

// How a person of the street is, as the exe keeps it.
enum class StreetMood : std::uint8_t { New, Met, Begged, Bribed, Threatened };

// Whether one of reputation `theirs` talks to a party of reputation
// `party`: theirs 0, or the party's of the same sign and further from 0.
[[nodiscard]] bool willTalk(int party, int theirs) noexcept;
// Whether, met, they talk (not refuse, offering to be begged, bribed or threatened).
[[nodiscard]] bool talks(StreetMood mood, int party, int theirs) noexcept;
// The row of npcBTB.txt they greet with; `famous`: the party has more fame than they.
[[nodiscard]] int greetingRow(const StreetRules& rules, StreetMood mood, int party, int theirs,
                              bool famous) noexcept;

[[nodiscard]] int diplomacy(const StreetRules& rules, int level, int mastery,
                            std::span<const std::uint32_t> hirelings) noexcept;
[[nodiscard]] int partyReputation(const StreetRules& rules, int reputation,
                                  std::span<const std::uint32_t> hirelings) noexcept;
[[nodiscard]] int bribePrice(const StreetRules& rules, int diplomacy, int bribes) noexcept;
enum class StreetWay : std::uint8_t { Beg, Bribe, Threat };
// What it takes off the reputation.
[[nodiscard]] int reputationLoss(const StreetRules& rules, StreetWay way, int diplomacy) noexcept;
// The row of GLOBAL.TXT of the word of reputation `reputation`.
[[nodiscard]] int reputationWordRow(const StreetRules& rules, int reputation) noexcept;

// The words of a greeting with their fields filled (read from the exe):
// %01 their name, %02 the character's, %03 and %09 his/her (theirs), %04 the
// bribe, %05 morning/day/evening, %06 sir/lady, %07 Sir/Lady, %10
// Lord/Lady (the character's sex), %08 a deed, %11 the party's reputation's
// word, %12 theirs, %13 a name like the character's, %14 and %16
// brother/sister (theirs), %15 daughter, %17 their share of gold.
struct GreetingFields {
    std::string name;
    int sex = 0;
    std::string character;
    int characterSex = 0;
    int bribe = 0;
    int hour = 0;
    std::string deed;
    std::string partyReputation;
    std::string theirReputation;
    std::string likeName;
    int percent = 0;
    // GLOBAL.TXT's row `n`.
    std::function<std::string(int)> text;
};
[[nodiscard]] std::string greetingWords(const StreetRules& rules, std::string_view words,
                                        const GreetingFields& fields);
// A name of `names` starting as `first` (read from the exe, with its quirks):
// between the first of them after the very first name and the last, the last
// left out; any name if none or one.
[[nodiscard]] std::size_t likeNameIndex(std::span<const std::string> names, char first, std::mt19937& random);

[[nodiscard]] core::Result<StreetRules> parseStreetRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<StreetRules> loadStreetRules(const std::filesystem::path& file);

} // namespace mm6r::rules
