#include "mm6r/rules/street.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>
#include <ranges>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

bool isStreetKind(const StreetRules& rules, int kind) noexcept {
    if (kind < 1 || rules.kindsPerFamily < 1) {
        return false;
    }
    return std::ranges::find(rules.families, (kind - 1) / rules.kindsPerFamily) != rules.families.end();
}

StreetMaking makeStreetPerson(const StreetRules& rules, int kind, std::span<const std::string> men,
                              std::span<const std::string> women,
                              std::span<const std::pair<std::uint32_t, int>> chances, std::mt19937& random) {
    // rand() % n, as the exe picks each (read from the exe): the name, the
    // portrait, the reputation, the profession.
    const auto roll = [&random](std::size_t count) {
        return count == 0 ? std::size_t{0} : std::uniform_int_distribution<std::size_t>(0, count - 1)(random);
    };
    StreetMaking out;
    const auto sex = rules.sexOfKind.find(kind);
    out.sex = sex != rules.sexOfKind.end() ? sex->second : 0;
    const auto names = out.sex == 0 ? men : women;
    if (!names.empty()) {
        out.name = names[roll(names.size())];
    }
    const auto& portraits = out.sex == 0 ? rules.menPortraits : rules.womenPortraits;
    if (!portraits.empty()) {
        out.picture = portraits[roll(portraits.size())];
    }
    const auto d100 = static_cast<int>(roll(100)) + 1;
    for (const auto& [highest, reputation] : rules.reputations) {
        if (d100 <= highest) {
            out.reputation = reputation;
            break;
        }
    }
    int total = 0;
    for (const auto& [number, chance] : chances) {
        total += chance;
    }
    if (total > 0) {
        const int pick = static_cast<int>(roll(static_cast<std::size_t>(total))) + 1;
        int sum = 0;
        for (const auto& [number, chance] : chances) {
            sum += chance;
            if (sum >= pick) {
                out.profession = number;
                break;
            }
        }
    }
    return out;
}

bool willTalk(int party, int theirs) noexcept {
    if (theirs == 0) {
        return true;
    }
    const bool sameSign = (party > 0) == (theirs > 0) && party != 0;
    return sameSign && std::abs(party) > std::abs(theirs);
}

bool talks(StreetMood mood, int party, int theirs) noexcept {
    switch (mood) {
    case StreetMood::New:
    case StreetMood::Met:
        return willTalk(party, theirs);
    case StreetMood::Threatened:
        return true;
    case StreetMood::Begged:
    case StreetMood::Bribed:
        return false;
    }
    return false;
}

int greetingRow(const StreetRules& rules, StreetMood mood, int party, int theirs, bool famous) noexcept {
    // The rows of npcBTB.txt (read from the exe).
    constexpr int kNotFamous = 6;
    if (!famous) {
        return kNotFamous;
    }
    if (mood == StreetMood::Begged) {
        return 3;
    }
    if (mood == StreetMood::Bribed) {
        return 4;
    }
    if (mood == StreetMood::Threatened) {
        return 5;
    }
    const bool met = mood == StreetMood::Met;
    const int great = rules.greatReputation;
    if (willTalk(party, theirs)) {
        if (party <= -great && theirs < 0) {
            return 8;
        }
        if (party >= great && theirs > 0) {
            return 9;
        }
        return met ? 2 : 1;
    }
    if (party <= -great && theirs > 0) {
        return 7;
    }
    if (party >= great && theirs < 0) {
        return 10;
    }
    if (party <= 0 && theirs > 0) {
        return met ? 15 : 11;
    }
    if (party >= 0 && theirs < 0) {
        return met ? 16 : 12;
    }
    if (party > 0 && theirs >= party) {
        return met ? 17 : 13;
    }
    if (party < 0 && theirs <= party) {
        return met ? 18 : 14;
    }
    return met ? 2 : 1;
}

int diplomacy(const StreetRules& rules, int level, int mastery,
              std::span<const std::uint32_t> hirelings) noexcept {
    int points = level;
    for (const auto profession : hirelings) {
        if (const auto found = rules.diplomacyOfProfession.find(profession);
            found != rules.diplomacyOfProfession.end()) {
            points += found->second;
        }
    }
    const auto factor = static_cast<std::size_t>(std::clamp(mastery - 1, 0, 2));
    return points * rules.diplomacyFactor.at(factor);
}

int partyReputation(const StreetRules& rules, int reputation,
                    std::span<const std::uint32_t> hirelings) noexcept {
    for (const auto profession : hirelings) {
        if (const auto found = rules.reputationOfProfession.find(profession);
            found != rules.reputationOfProfession.end()) {
            reputation += found->second;
        }
    }
    return reputation;
}

int bribePrice(const StreetRules& rules, int diplomacy, int bribes) noexcept {
    return std::max(rules.bribeLeast, (100 - diplomacy) * (bribes + 1) * rules.bribeGold / 100);
}

int reputationLoss(const StreetRules& rules, StreetWay way, int diplomacy) noexcept {
    int loss = rules.threatLoss;
    if (way == StreetWay::Beg) {
        loss = rules.begLoss;
    } else if (way == StreetWay::Bribe) {
        loss = rules.bribeLoss;
    }
    return std::max(0, loss - diplomacy);
}

int reputationWordRow(const StreetRules& rules, int reputation) noexcept {
    for (const auto& [least, row] : rules.words.reputations) {
        if (reputation >= least) {
            return row;
        }
    }
    return rules.words.reputations.empty() ? 0 : rules.words.reputations.back().second;
}

std::string greetingWords(const StreetRules& rules, std::string_view words, const GreetingFields& fields) {
    const auto& w = rules.words;
    const auto text = [&fields](int row) { return fields.text ? fields.text(row) : std::string(); };
    // The hour's word (read from the exe): morning from 5 to 10, day to 19.
    constexpr int kMorning = 5;
    constexpr int kDay = 11;
    constexpr int kEvening = 20;
    std::string out;
    for (std::size_t at = 0; at < words.size(); ++at) {
        if (words[at] != '%' || at + 2 >= words.size() ||
            std::isdigit(static_cast<unsigned char>(words[at + 1])) == 0 ||
            std::isdigit(static_cast<unsigned char>(words[at + 2])) == 0) {
            out += words[at];
            continue;
        }
        const int field = ((words[at + 1] - '0') * 10) + (words[at + 2] - '0');
        const bool man = fields.characterSex == 0;
        const bool he = fields.sex == 0;
        switch (field) {
        case 1:
            out += fields.name;
            break;
        case 2:
            out += fields.character;
            break;
        case 3:
        case 9:
            out += text(he ? w.his : w.her);
            break;
        case 4:
            out += std::to_string(fields.bribe);
            break;
        case 5: {
            int row = w.evening;
            if (fields.hour >= kMorning && fields.hour < kDay) {
                row = w.morning;
            } else if (fields.hour >= kDay && fields.hour < kEvening) {
                row = w.day;
            }
            out += text(row);
            break;
        }
        case 6:
            out += text(man ? w.sir : w.lady);
            break;
        case 7:
            out += text(man ? w.sirTitle : w.ladyTitle);
            break;
        case 8:
            out += fields.deed;
            break;
        case 10:
            out += text(man ? w.lord : w.ladyTitle);
            break;
        case 11:
            out += fields.partyReputation;
            break;
        case 12:
            out += fields.theirReputation;
            break;
        case 13:
            out += fields.likeName;
            break;
        case 14:
        case 16:
            out += text(he ? w.brother : w.sister);
            break;
        case 15:
            out += text(w.daughter);
            break;
        case 17:
            out += std::to_string(fields.percent);
            break;
        default:
            out += words.substr(at, 3);
            break;
        }
        at += 2;
    }
    return out;
}

std::size_t likeNameIndex(std::span<const std::string> names, char first, std::mt19937& random) {
    const auto lower = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
    const auto roll = [&random](std::size_t count) {
        return count == 0 ? std::size_t{0} : std::uniform_int_distribution<std::size_t>(0, count - 1)(random);
    };
    std::size_t firstMatch = 0; // the very first name is never taken for one (read from the exe)
    std::size_t lastMatch = 0;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (!names[i].empty() && lower(names[i].front()) == lower(first)) {
            if (firstMatch == 0) {
                firstMatch = i;
            } else {
                lastMatch = i;
            }
        }
    }
    if (firstMatch != 0 && lastMatch > firstMatch) {
        return firstMatch + roll(lastMatch - firstMatch);
    }
    return roll(names.size());
}

namespace {

bool readInt(const nlohmann::json& object, const char* key, int& out) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number_integer()) {
        return false;
    }
    out = found->get<int>();
    return true;
}

template <typename T>
bool readList(const nlohmann::json& object, const char* key, std::vector<T>& out) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_array()) {
        return false;
    }
    for (const auto& value : *found) {
        if (!value.is_number_integer()) {
            return false;
        }
        out.push_back(value.get<T>());
    }
    return true;
}

// {"number": value} with whole numbers.
template <typename K>
bool readMap(const nlohmann::json& object, const char* key, std::map<K, int>& out) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_object()) {
        return false;
    }
    for (const auto& [name, value] : found->items()) {
        int number = 0;
        const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), number);
        if (error != std::errc{} || end != name.data() + name.size() || !value.is_number_integer()) {
            return false;
        }
        out[static_cast<K>(number)] = value.get<int>();
    }
    return true;
}

// [[a, b], ...] of whole numbers.
bool readPairs(const nlohmann::json& object, const char* key, std::vector<std::pair<int, int>>& out) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_array()) {
        return false;
    }
    for (const auto& pair : *found) {
        if (!pair.is_array() || pair.size() != 2 || !pair[0].is_number_integer() ||
            !pair[1].is_number_integer()) {
            return false;
        }
        out.emplace_back(pair[0].get<int>(), pair[1].get<int>());
    }
    return true;
}

} // namespace

Result<StreetRules> parseStreetRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    StreetRules out;
    const auto entry = root.find("street");
    if (entry == root.end()) {
        return out;
    }
    const auto at = std::format("{}: street", source);
    if (!entry->is_object()) {
        return makeError("an object is required", at);
    }
    const auto& s = *entry;
    std::array<int, 3> factor{};
    std::vector<int> factors;
    const bool ok =
        readList(s, "families", out.families) && readInt(s, "kindsPerFamily", out.kindsPerFamily) &&
        readMap(s, "sexOfKind", out.sexOfKind) && readList(s, "menPortraits", out.menPortraits) &&
        readList(s, "womenPortraits", out.womenPortraits) && readPairs(s, "reputations", out.reputations) &&
        readInt(s, "fameDivisor", out.fameDivisor) && readInt(s, "greatReputation", out.greatReputation) &&
        readMap(s, "diplomacyOfProfession", out.diplomacyOfProfession) &&
        readList(s, "diplomacyFactor", factors) && factors.size() == factor.size() &&
        readMap(s, "reputationOfProfession", out.reputationOfProfession) &&
        readInt(s, "begLoss", out.begLoss) && readInt(s, "bribeLoss", out.bribeLoss) &&
        readInt(s, "threatLoss", out.threatLoss) && readInt(s, "bribeGold", out.bribeGold) &&
        readInt(s, "bribeLeast", out.bribeLeast) && readList(s, "deeds", out.deeds);
    if (!ok || out.kindsPerFamily < 1 || out.fameDivisor < 1) {
        return makeError("a field is missing or not whole numbers", at);
    }
    std::ranges::copy(factors, out.diplomacyFactor.begin());
    const auto words = s.find("words");
    if (words == s.end() || !words->is_object()) {
        return makeError("an object of rows is required", at + ".words");
    }
    auto& w = out.words;
    const bool wordsOk =
        readInt(*words, "his", w.his) && readInt(*words, "her", w.her) && readInt(*words, "sir", w.sir) &&
        readInt(*words, "Sir", w.sirTitle) && readInt(*words, "lady", w.lady) &&
        readInt(*words, "Lord", w.lord) && readInt(*words, "Lady", w.ladyTitle) &&
        readInt(*words, "brother", w.brother) && readInt(*words, "sister", w.sister) &&
        readInt(*words, "daughter", w.daughter) && readInt(*words, "morning", w.morning) &&
        readInt(*words, "day", w.day) && readInt(*words, "evening", w.evening) &&
        readPairs(*words, "reputations", w.reputations) && readInt(*words, "noDeed", w.noDeed);
    if (!wordsOk) {
        return makeError("a row is missing or not a whole number", at + ".words");
    }
    return out;
}

Result<StreetRules> loadStreetRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseStreetRules(text.value(), file.generic_string());
}

} // namespace mm6r::rules
