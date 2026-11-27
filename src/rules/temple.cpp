#include "mm6r/rules/temple.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <string>
#include <system_error>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// The game's ticks a day: 256 a minute (GameClock).
constexpr std::int64_t kTicksPerDay = std::int64_t{256} * 60 * 24;
constexpr std::int64_t kWeek = 7;

// The day of the week a condition began, 1 to 7, as the exe counts it.
int dayOf(std::int64_t began) noexcept {
    return static_cast<int>((began / kTicksPerDay) % kWeek) + 1;
}

bool listed(const std::vector<std::uint32_t>& houses, std::uint32_t house) {
    return std::ranges::find(houses, house) != houses.end();
}

const std::vector<std::size_t>& kept(const TempleRules& rules, std::uint32_t house) {
    static const std::vector<std::size_t> kNone;
    const auto found = rules.keeps.find(house);
    return found != rules.keeps.end() ? found->second : kNone;
}

bool set(const Character& character, std::size_t condition) noexcept {
    return condition < character.conditions.size() && character.conditions.at(condition) != 0;
}

Result<std::uint32_t> houseNumber(const std::string& key, const std::string& where) {
    std::uint32_t house = 0;
    const auto* end = key.data() + key.size();
    const auto [stop, error] = std::from_chars(key.data(), end, house);
    if (error != std::errc() || stop != end) {
        return makeError("a house's number is required", where);
    }
    return house;
}

} // namespace

std::size_t worstCondition(const Character& character) noexcept {
    for (std::size_t c = character.conditions.size(); c-- > 0;) {
        if (character.conditions.at(c) != 0) {
            return c;
        }
    }
    return kConditions;
}

int healPrice(const TempleRules& rules, const Character& character, double multiplier) noexcept {
    const auto worst = worstCondition(character);
    int day = 0;
    int factor = 1;
    std::size_t light = kConditions;
    for (const auto& severity : rules.severities) {
        light = std::min(light, severity.from);
    }
    const auto heavy = std::ranges::find_if(
        rules.severities, [&](const auto& s) { return worst < kConditions && worst >= s.from; });
    if (heavy != rules.severities.end()) {
        factor = heavy->factor;
        day = dayOf(character.conditions.at(worst));
    } else {
        for (std::size_t c = 0; c < light && c < character.conditions.size(); ++c) {
            day = std::max(day, dayOf(character.conditions.at(c)));
        }
        day = std::max(day, 1);
    }
    const auto price = static_cast<int>(static_cast<double>(day * factor) * static_cast<float>(multiplier));
    return std::max(price, 1);
}

bool offersHealing(const TempleRules& rules, std::uint32_t house, const Character& character,
                   int fullHitPoints, int fullSpellPoints) noexcept {
    const bool full = character.hitPoints >= fullHitPoints && character.spellPoints >= fullSpellPoints;
    const auto& keeps = kept(rules, house);
    if (listed(rules.healsBeside, house) && !keeps.empty()) {
        const auto first = *std::ranges::min_element(keeps);
        for (std::size_t c = 0; c < first; ++c) {
            if (set(character, c) && (c + 1 != first || !set(character, first))) {
                return true;
            }
        }
        return !full && std::ranges::none_of(keeps, [&](std::size_t c) { return set(character, c); });
    }
    if (worstCondition(character) == kConditions && full) {
        return false;
    }
    return listed(rules.healsEverything, house) || !set(character, rules.refusedWhile);
}

void heal(const TempleRules& rules, std::uint32_t house, Character& character,
          const std::function<std::pair<int, int>(const Character&)>& fullPoints) {
    const auto& keeps = kept(rules, house);
    bool stays = false;
    for (std::size_t c = 0; c < character.conditions.size(); ++c) {
        if (std::ranges::find(keeps, c) != keeps.end()) {
            stays = stays || character.conditions.at(c) != 0;
        } else {
            character.conditions.at(c) = 0;
        }
    }
    if (!stays) {
        const auto [hitPoints, spellPoints] = fullPoints(character);
        character.hitPoints = hitPoints;
        character.spellPoints = spellPoints;
    }
}

int donationPrice(double multiplier) noexcept {
    return static_cast<int>(static_cast<float>(multiplier));
}

int donatedReputation(const TempleRules& rules, std::uint32_t house, int reputation) noexcept {
    if (reputation < rules.reputationUpTo) {
        reputation = std::min(reputation + rules.reputation, rules.reputationUpTo);
    }
    if (const auto lowering = rules.lowers.find(house);
        lowering != rules.lowers.end() && reputation > lowering->second.above) {
        reputation -= lowering->second.by;
    }
    return reputation;
}

Result<TempleRules> parseTempleRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    TempleRules out;
    const auto entry = root.find("temples");
    if (entry == root.end()) {
        return out;
    }
    const auto at = [&](std::string_view field) { return std::format("{}: temples.{}", source, field); };
    if (!entry->is_object()) {
        return makeError("an object is required", std::format("{}: temples", source));
    }
    const auto severities = entry->find("severities");
    if (severities == entry->end() || !severities->is_array()) {
        return makeError("an array is required", at("severities"));
    }
    for (const auto& s : *severities) {
        if (!s.is_object() || !s.contains("from") || !s["from"].is_number_unsigned() ||
            !s.contains("factor") || !s["factor"].is_number_integer()) {
            return makeError("from and factor are required", at("severities"));
        }
        out.severities.push_back({.from = s["from"].get<std::size_t>(), .factor = s["factor"].get<int>()});
    }
    for (const auto& [name, field] :
         {std::pair{"healsEverything", &out.healsEverything}, std::pair{"healsBeside", &out.healsBeside}}) {
        const auto list = entry->find(name);
        if (list == entry->end()) {
            continue;
        }
        if (!list->is_array() ||
            !std::ranges::all_of(*list, [](const nlohmann::json& h) { return h.is_number_unsigned(); })) {
            return makeError("an array of house numbers is required", at(name));
        }
        *field = list->get<std::vector<std::uint32_t>>();
    }
    out.refusedWhile = entry->value("refusedWhile", kConditions);
    if (const auto keeps = entry->find("keeps"); keeps != entry->end()) {
        if (!keeps->is_object()) {
            return makeError("an object is required", at("keeps"));
        }
        for (const auto& [key, list] : keeps->items()) {
            auto house = houseNumber(key, at("keeps." + key));
            if (!house) {
                return house.error();
            }
            if (!list.is_array() ||
                !std::ranges::all_of(list, [](const nlohmann::json& c) { return c.is_number_unsigned(); })) {
                return makeError("an array of conditions is required", at("keeps." + key));
            }
            out.keeps.emplace(house.value(), list.get<std::vector<std::size_t>>());
        }
    }
    const auto donation = entry->find("donation");
    if (donation == entry->end() || !donation->is_object()) {
        return makeError("an object is required", at("donation"));
    }
    out.reputation = donation->value("reputation", 0);
    out.reputationUpTo = donation->value("upTo", 0);
    if (const auto lowers = donation->find("lowers"); lowers != donation->end()) {
        if (!lowers->is_object()) {
            return makeError("an object is required", at("donation.lowers"));
        }
        for (const auto& [key, lowering] : lowers->items()) {
            auto house = houseNumber(key, at("donation.lowers." + key));
            if (!house) {
                return house.error();
            }
            if (!lowering.is_object()) {
                return makeError("by and above are required", at("donation.lowers." + key));
            }
            out.lowers.emplace(house.value(), TempleRules::Lowering{.by = lowering.value("by", 0),
                                                                    .above = lowering.value("above", 0)});
        }
    }
    return out;
}

Result<TempleRules> loadTempleRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseTempleRules(text.value(), file.generic_string());
}

} // namespace mm6r::rules
