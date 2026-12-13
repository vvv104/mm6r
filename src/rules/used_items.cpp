#include "mm6r/rules/used_items.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <stdexcept>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// Thrown inside the two parses alone, where the JSON library throws too.
MonthGifts monthsOf(const nlohmann::json& list) {
    // As the saves order them (Character::resistances).
    constexpr std::array<std::string_view, 5> kResistances{"fire", "cold", "electricity", "poison", "magic"};
    MonthGifts out;
    if (!list.is_array() || list.size() != out.size()) {
        throw std::invalid_argument("twelve months are required");
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto key = list.at(i).at(0).get<std::string>();
        auto& gift = out.at(i);
        gift.text = list.at(i).at(1).get<std::size_t>();
        gift.statistic = statisticOf(key);
        if (!gift.statistic) {
            gift.resistance =
                static_cast<std::size_t>(std::ranges::find(kResistances, key) - kResistances.begin());
            if (gift.resistance == kResistances.size()) {
                throw std::invalid_argument("no such statistic or resistance");
            }
        }
    }
    return out;
}

// The object `name` of `root`, or null.
const nlohmann::json* objectOf(const nlohmann::json& root, const char* name) {
    const auto found = root.is_object() ? root.find(name) : root.end();
    return root.is_object() && found != root.end() && found->is_object() ? &*found : nullptr;
}

} // namespace

Result<UsedItemRules> parseUsedItems(std::string_view json, std::string_view source,
                                     const CharacterRules& characters) {
    const auto where = std::format("{}: usedItems", source);
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    const auto* u = objectOf(root, "usedItems");
    if (u == nullptr) {
        return makeError("an object is required", where);
    }
    UsedItemRules out;
    try {
        out.reaction = u->at("reaction").get<std::string>();
        out.spark = u->at("spark").get<std::string>();
        for (const auto& [number, i] : u->at("items").items()) {
            out.items[std::stoi(number)] = {.sound = i.at("sound").get<std::uint32_t>(),
                                            .gone = i.value("gone", false),
                                            .skillPoints = i.value("skillPoints", 0),
                                            .text = i.value("text", std::size_t{0}),
                                            .fate = i.value("fate", false)};
        }
        const auto& fate = u->at("fate");
        out.months = monthsOf(fate.at("months"));
        out.permanentText = fate.at("permanentText").get<std::size_t>();
        out.fateSound = fate.at("sound").get<std::uint32_t>();
        for (const auto& [day, name] : fate.at("days").items()) {
            const auto found =
                std::ranges::find(characters.conditions, name.get<std::string>(), &ConditionDef::key);
            if (found == characters.conditions.end()) {
                return makeError("no such condition", where);
            }
            out.days[std::stoi(day)] = static_cast<std::size_t>(found - characters.conditions.begin());
        }
    } catch (const std::exception& e) {
        return makeError(std::format("does not read: {}", e.what()), where);
    }
    return out;
}

Result<PilgrimageRules> parsePilgrimage(std::string_view json, std::string_view source) {
    const auto where = std::format("{}: pilgrimage", source);
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    const auto* p = objectOf(root, "pilgrimage");
    if (p == nullptr) {
        return makeError("an object is required", where);
    }
    PilgrimageRules out;
    try {
        out.topic = p->at("topic").get<std::uint32_t>();
        out.clears = p->at("clears").get<std::array<std::int32_t, 2>>();
        out.prayed = p->at("prayed").get<std::int32_t>();
        out.goText = p->at("goText").get<std::size_t>();
        out.waitText = p->at("waitText").get<std::size_t>();
        out.months = monthsOf(p->at("months"));
    } catch (const std::exception& e) {
        return makeError(std::format("does not read: {}", e.what()), where);
    }
    return out;
}

std::optional<ItemUse> useItem(const UsedItemRules& rules, int number, Character& character, int month,
                               int day, std::int64_t now) {
    const auto found = rules.items.find(number);
    if (found == rules.items.end()) {
        return std::nullopt;
    }
    ItemUse use{.item = &found->second};
    character.skillPoints += found->second.skillPoints;
    if (!found->second.fate || month < 0 || static_cast<std::size_t>(month) >= rules.months.size()) {
        return use;
    }
    constexpr int kDaysPerWeek = 7;
    use.raised = ((day - 1) / kDaysPerWeek) + 1;
    use.gift = &rules.months.at(static_cast<std::size_t>(month));
    auto& base = use.gift->statistic ? character.statistics.at(static_cast<std::size_t>(*use.gift->statistic))
                                     : character.resistances.at(use.gift->resistance);
    base += use.raised;
    if (const auto fate = rules.days.find(day); fate != rules.days.end()) {
        character.conditions.at(fate->second) = now;
        use.struck = true;
    }
    return use;
}

} // namespace mm6r::rules
