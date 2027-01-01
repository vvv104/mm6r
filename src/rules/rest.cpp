#include "mm6r/rules/rest.h"

#include "mm6r/core/random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <string>
#include <system_error>
#include <type_traits>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr int kHoursPerDay = 24;
constexpr int kMinutesPerHour = 60;
constexpr int kPercent = 100;

bool set(const Character& character, std::size_t condition) noexcept {
    return condition < character.conditions.size() && character.conditions.at(condition) != 0;
}

bool anySet(const Character& character, const std::vector<std::size_t>& conditions) noexcept {
    return std::ranges::any_of(conditions, [&](std::size_t c) { return set(character, c); });
}

// The temporary bonuses of a character, which a rest takes away.
void clearBonuses(Character& character) noexcept {
    character.statisticBonuses = {};
    character.armorClassBonus = 0;
    character.levelBonus = 0;
    character.resistanceBonuses = {};
}

template <typename Key>
Result<Key> numberKey(const std::string& key, const std::string& where) {
    Key value = 0;
    const auto* end = key.data() + key.size();
    const auto [stop, error] = std::from_chars(key.data(), end, value);
    if (error != std::errc() || stop != end) {
        return makeError("a number is required", where);
    }
    return value;
}

} // namespace

Result<RestRules> parseRestRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto entry = root.find("rest");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", std::format("{}: rest", source));
    }
    const auto& r = *entry;
    std::string missing;
    // The value at `pointer` (under rest), if it is of the kind asked.
    const auto field = [&](const char* pointer) -> const nlohmann::json* {
        const nlohmann::json::json_pointer at(pointer);
        if (!r.contains(at)) {
            missing = missing.empty() ? pointer : missing;
            return nullptr;
        }
        return &r.at(at);
    };
    const auto integer = [&](const char* pointer, auto& out) {
        const auto* value = field(pointer);
        if (value == nullptr || !value->is_number_integer()) {
            missing = missing.empty() ? pointer : missing;
            return;
        }
        out = value->get<std::remove_reference_t<decltype(out)>>();
    };
    const auto list = [&](const char* pointer, auto& out) {
        const auto* value = field(pointer);
        if (value == nullptr || !value->is_array() ||
            !std::ranges::all_of(*value, [](const nlohmann::json& v) { return v.is_number_unsigned(); })) {
            missing = missing.empty() ? pointer : missing;
            return;
        }
        out = value->get<std::remove_reference_t<decltype(out)>>();
    };
    // A map of numbers by number keys.
    const auto numbered = [&](const char* pointer, auto& out) {
        const auto* value = field(pointer);
        if (value == nullptr || !value->is_object()) {
            missing = missing.empty() ? pointer : missing;
            return;
        }
        for (const auto& [key, number] : value->items()) {
            auto parsed = numberKey<typename std::remove_reference_t<decltype(out)>::key_type>(key, pointer);
            if (!parsed || !number.is_number_integer()) {
                missing = missing.empty() ? pointer : missing;
                return;
            }
            out.emplace(parsed.value(), number.get<int>());
        }
    };
    RestRules out;
    integer("/hostileRadius/outdoors", out.hostileOutdoors);
    integer("/hostileRadius/indoors", out.hostileIndoors);
    const auto* states = field("/notHostileStates");
    if (states != nullptr && states->is_array() &&
        std::ranges::all_of(*states, [](const nlohmann::json& v) { return v.is_number_integer(); })) {
        out.notHostileStates = states->get<std::vector<int>>();
    } else {
        missing = missing.empty() ? "/notHostileStates" : missing;
    }
    integer("/food/indoors", out.indoorsFood);
    integer("/food/other", out.otherFood);
    numbered("/food/tileSets", out.tileSetFood);
    numbered("/hirelings", out.hirelingFood);
    integer("/leastFood", out.leastFood);
    integer("/healMinutes", out.healMinutes);
    integer("/dawnHour", out.dawnHour);
    integer("/roomAfterDawn", out.roomAfterDawn);
    integer("/waits/hour", out.hourWait);
    integer("/waits/minutes", out.minutesWait);
    integer("/minutesPerFrame", out.minutesPerFrame);
    integer("/framesPerSecond", out.framesPerSecond);
    list("/clears", out.clears);
    list("/noHeal", out.noHeal);
    list("/noSpellPoints", out.noSpellPoints);
    integer("/sleep", out.sleep);
    if (const auto* divisors = field("/divisors"); divisors != nullptr && divisors->is_array()) {
        for (const auto& d : *divisors) {
            const auto conditions = d.find("conditions");
            const auto by = d.find("by");
            if (!d.is_object() || conditions == d.end() || !conditions->is_array() || by == d.end() ||
                !by->is_number_integer()) {
                missing = missing.empty() ? "/divisors" : missing;
                break;
            }
            out.divisors.push_back(
                {.conditions = conditions->get<std::vector<std::size_t>>(), .by = by->get<int>()});
        }
    } else {
        missing = missing.empty() ? "/divisors" : missing;
    }
    integer("/encounter/tries", out.encounter.tries);
    integer("/encounter/outdoors/from", out.encounter.outdoorsFrom);
    integer("/encounter/outdoors/spread", out.encounter.outdoorsSpread);
    integer("/encounter/outdoors/clearOfModels", out.encounter.clearOfModels);
    integer("/encounter/indoors/from", out.encounter.indoorsFrom);
    integer("/encounter/indoors/spread", out.encounter.indoorsSpread);
    integer("/encounter/indoors/floorReach", out.encounter.floorReach);
    list("/encounter/notCounted/families", out.encounter.notCounted);
    integer("/encounter/notCounted/kindsPerFamily", out.encounter.kindsPerFamily);
    integer("/encounter/minutes/from", out.encounter.minutesFrom);
    integer("/encounter/minutes/spread", out.encounter.minutesSpread);
    integer("/encounter/text", out.encounter.text);
    integer("/encounter/sound", out.encounter.sound);
    integer("/withoutRest/hour", out.missedHour);
    integer("/withoutRest/weakFrom", out.weakFrom);
    integer("/withoutRest/weak", out.weak);
    integer("/withoutRest/harmAbove", out.harmAbove);
    integer("/withoutRest/deadPercent", out.deadPercent);
    integer("/withoutRest/insanePercent", out.insanePercent);
    integer("/withoutRest/dead", out.dead);
    integer("/withoutRest/insane", out.insane);
    if (!missing.empty()) {
        return makeError("a field is missing or of the wrong kind",
                         std::format("{}: rest{}", source, missing));
    }
    if (out.minutesPerFrame <= 0 || out.framesPerSecond <= 0 || out.healMinutes <= 0 || out.leastFood < 0 ||
        out.weak >= kConditions || out.dead >= kConditions || out.insane >= kConditions ||
        out.sleep >= kConditions || out.encounter.tries <= 0 || out.encounter.outdoorsSpread <= 0 ||
        out.encounter.indoorsSpread <= 0 || out.encounter.kindsPerFamily <= 0 ||
        out.encounter.minutesSpread <= 0) {
        return makeError("positive minutes and conditions are required", std::format("{}: rest", source));
    }
    return out;
}

Result<RestRules> loadRestRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseRestRules(text.value(), file.generic_string());
}

int restFood(const RestRules& rules, bool indoors, std::optional<std::uint16_t> tileSet,
             std::span<const std::uint32_t> professions) {
    int food = rules.otherFood;
    if (indoors) {
        food = rules.indoorsFood;
    } else if (tileSet) {
        if (const auto found = rules.tileSetFood.find(*tileSet); found != rules.tileSetFood.end()) {
            food = found->second;
        }
    }
    for (const auto& [profession, off] : rules.hirelingFood) {
        if (std::ranges::find(professions, profession) != professions.end()) {
            food -= off;
        }
    }
    return std::max(food, rules.leastFood);
}

int minutesToDawn(const RestRules& rules, int hour, int minute) {
    const int now = hour % kHoursPerDay;
    const int dawn = now < rules.dawnHour ? rules.dawnHour : rules.dawnHour + kHoursPerDay;
    return ((dawn - now) * kMinutesPerHour) - minute;
}

void restHeal(const RestRules& rules, Character& character,
              const std::function<std::pair<int, int>(const Character&)>& fullPoints) {
    clearBonuses(character);
    character.buffs = {};
    if (anySet(character, rules.noHeal)) {
        return;
    }
    for (const auto condition : rules.clears) {
        if (condition < character.conditions.size()) {
            character.conditions.at(condition) = 0;
        }
    }
    auto [hitPoints, spellPoints] = fullPoints(character);
    const auto divisor = std::ranges::find_if(
        rules.divisors, [&](const RestRules::Divisor& d) { return anySet(character, d.conditions); });
    if (divisor != rules.divisors.end() && divisor->by > 0) {
        hitPoints /= divisor->by;
        spellPoints /= divisor->by;
    }
    if (anySet(character, rules.noSpellPoints)) {
        spellPoints = 0;
    }
    character.hitPoints = hitPoints;
    character.spellPoints = spellPoints;
}

void missRest(const RestRules& rules, std::span<Character> characters, std::int32_t& food, int days,
              std::int64_t now, std::mt19937& random) {
    if (days < rules.weakFrom) {
        return;
    }
    for (auto& character : characters) {
        if (!set(character, rules.weak)) {
            character.conditions.at(rules.weak) = now;
        }
    }
    if (food == 0) {
        for (auto& character : characters) {
            character.hitPoints = (character.hitPoints / (days + 1)) + 1;
        }
    } else {
        --food;
    }
    if (days <= rules.harmAbove) {
        return;
    }
    for (auto& character : characters) {
        clearBonuses(character);
        if (anySet(character, rules.noHeal)) {
            continue;
        }
        if (core::below(random, kPercent) < days * rules.deadPercent) {
            character.conditions.at(rules.dead) = now;
            character.hitPoints = 0;
            character.spellPoints = 0;
        } else if (core::below(random, kPercent) < days * rules.insanePercent) {
            character.conditions.at(rules.insane) = now;
        }
    }
}

} // namespace mm6r::rules
