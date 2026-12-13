#include "mm6r/rules/chests.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <type_traits>
#include <utility>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

std::optional<ChestRules::Traps> parseTraps(const nlohmann::json& t) {
    const auto ints = [](const nlohmann::json& v) {
        return v.is_array() &&
               std::ranges::all_of(v, [](const nlohmann::json& one) { return one.is_number_integer(); });
    };
    const auto has = [&](const char* key, bool (*kind)(const nlohmann::json&)) {
        return t.contains(key) && kind(t.at(key));
    };
    const auto integer = [](const nlohmann::json& v) { return v.is_number_integer(); };
    const auto number = [](const nlohmann::json& v) { return v.is_number(); };
    const auto three = [](const nlohmann::json& v) {
        return v.is_array() && v.size() == 3 &&
               std::ranges::all_of(v, [](const nlohmann::json& one) { return one.is_number_integer(); });
    };
    const auto two = [](const nlohmann::json& v) {
        return v.is_array() && v.size() == 2 &&
               std::ranges::all_of(v, [](const nlohmann::json& one) { return one.is_number_integer(); });
    };
    if (!t.is_object() || !has("flag", integer) || !has("disarmRoll", integer) ||
        !has("lockTimes", integer) || !has("disarmTimes", three) || !has("perceptionTimes", three) ||
        !has("avoid", two) || !has("damage", two) || !has("toward", number) || !has("nearDivisor", number) ||
        !has("fullWithin", number) || !has("reachesWithin", number) || !t.contains("doubling") ||
        !t.at("doubling").is_object() || !t.contains("hirelings") || !t.at("hirelings").is_object() ||
        !t.contains("bursts") || !t.at("bursts").is_array()) {
        return std::nullopt;
    }
    ChestRules::Traps out;
    out.flag = t.at("flag").get<std::uint16_t>();
    out.disarmRoll = t.at("disarmRoll").get<int>();
    out.lockTimes = t.at("lockTimes").get<int>();
    out.disarmTimes = t.at("disarmTimes").get<std::array<int, 3>>();
    out.perceptionTimes = t.at("perceptionTimes").get<std::array<int, 3>>();
    out.avoidAdd = t.at("avoid")[0].get<int>();
    out.avoidFrom = t.at("avoid")[1].get<int>();
    out.damage = t.at("damage")[0].get<int>();
    out.die = t.at("damage")[1].get<int>();
    if (t.contains("sound") && t.at("sound").is_number_integer()) {
        out.sound = t.at("sound").get<std::uint32_t>();
    }
    out.toward = t.at("toward").get<float>();
    out.nearDivisor = t.at("nearDivisor").get<float>();
    out.fullWithin = t.at("fullWithin").get<float>();
    out.reachesWithin = t.at("reachesWithin").get<float>();
    const auto& doubling = t.at("doubling");
    for (const char* key : {"cloaks", "hands", "specials"}) {
        if (!doubling.contains(key) || !ints(doubling.at(key))) {
            return std::nullopt;
        }
    }
    out.doublingCloaks = doubling.at("cloaks").get<std::vector<std::int32_t>>();
    out.doublingHands = doubling.at("hands").get<std::vector<std::int32_t>>();
    out.doublingSpecials = doubling.at("specials").get<std::vector<int>>();
    for (const auto& [profession, adds] : t.at("hirelings").items()) {
        if (!adds.is_number_integer() || profession.empty() ||
            !std::ranges::all_of(profession, [](char ch) { return ch >= '0' && ch <= '9'; })) {
            return std::nullopt;
        }
        out.hirelings[static_cast<std::uint32_t>(std::stoul(profession))] = adds.get<int>();
    }
    for (const auto& burst : t.at("bursts")) {
        if (!two(burst)) {
            return std::nullopt;
        }
        out.bursts.push_back({.object = burst[0].get<std::uint16_t>(), .harmKind = burst[1].get<int>()});
    }
    if (out.bursts.empty() || out.disarmRoll <= 0 || out.die <= 0 || out.nearDivisor <= 0.0f ||
        out.fullWithin <= 0.0f || out.reachesWithin < out.fullWithin) {
        return std::nullopt;
    }
    return out;
}

std::size_t masteryIndex(Mastery mastery) {
    return mastery == Mastery::None ? 0 : static_cast<std::size_t>(mastery) - 1;
}

bool whole(const CharacterItem* item) {
    return item != nullptr && item->number != 0 && (item->flags & kBroken) == 0;
}

template <typename T, typename U>
bool among(const std::vector<T>& list, U value) {
    return std::ranges::find(list, static_cast<T>(value)) != list.end();
}

} // namespace

Result<ChestRules> parseChestRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto entry = root.find("chests");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", std::format("{}: chests", source));
    }
    const auto& c = *entry;
    std::string missing;
    const auto integer = [&](const char* pointer, auto& out) {
        const nlohmann::json::json_pointer at(pointer);
        if (!c.contains(at) || !c.at(at).is_number_integer()) {
            missing = missing.empty() ? pointer : missing;
            return;
        }
        out = c.at(at).get<std::remove_reference_t<decltype(out)>>();
    };
    ChestRules out;
    integer("/nothing", out.nothingBelow);
    integer("/gold", out.goldBelow);
    integer("/extraRolls", out.extraRolls);
    integer("/grid/0", out.columns);
    integer("/grid/1", out.rows);
    integer("/wands/items/0", out.firstWand);
    integer("/wands/items/1", out.lastWand);
    integer("/wands/charges/0", out.wandCharges[0]);
    integer("/wands/charges/1", out.wandCharges[1]);
    if (const nlohmann::json::json_pointer at("/gridAt"); c.contains(at) && c.at(at).is_array()) {
        for (const auto& corner : c.at(at)) {
            if (!corner.is_array() || corner.size() != 2 || !corner[0].is_number_integer() ||
                !corner[1].is_number_integer()) {
                missing = missing.empty() ? "/gridAt" : missing;
                break;
            }
            out.gridAt.push_back({corner[0].get<int>(), corner[1].get<int>()});
        }
    } else {
        missing = missing.empty() ? "/gridAt" : missing;
    }
    const auto pair = [](const nlohmann::json& v) {
        return v.is_array() && v.size() == 2 && v[0].is_number_integer() && v[1].is_number_integer() &&
               v[0].get<int>() <= v[1].get<int>();
    };
    if (const nlohmann::json::json_pointer at("/levels"); c.contains(at) && c.at(at).is_array()) {
        for (const auto& row : c.at(at)) {
            if (!row.is_array() || !std::ranges::all_of(row, pair)) {
                missing = missing.empty() ? "/levels" : missing;
                break;
            }
            auto& levels = out.levels.emplace_back();
            levels.reserve(row.size());
            for (const auto& range : row) {
                levels.push_back({range[0].get<int>(), range[1].get<int>()});
            }
        }
    } else {
        missing = missing.empty() ? "/levels" : missing;
    }
    if (!missing.empty()) {
        return makeError("a field is missing or of the wrong kind",
                         std::format("{}: chests{}", source, missing));
    }
    if (const auto traps = c.find("traps"); traps != c.end()) {
        auto parsed = parseTraps(*traps);
        if (!parsed) {
            return makeError("a field is missing or of the wrong kind",
                             std::format("{}: chests/traps", source));
        }
        out.traps = std::move(*parsed);
    }
    if (out.columns <= 0 || out.rows <= 0 || out.extraRolls <= 0 || out.wandCharges[0] > out.wandCharges[1]) {
        return makeError("a grid, rolls and charges are required", std::format("{}: chests", source));
    }
    return out;
}

Result<ChestRules> loadChestRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseChestRules(text.value(), file.generic_string());
}

Find findOf(const ChestRules& rules, std::size_t percent) noexcept {
    const auto value = static_cast<int>(percent);
    if (value < rules.nothingBelow) {
        return Find::Nothing;
    }
    return value < rules.goldBelow ? Find::Gold : Find::Item;
}

std::optional<CharacterItem> goldOf(const TreasureGold& gold, int level, const ChestRandom& random) {
    if (level < 1 || static_cast<std::size_t>(level) > gold.levels.size()) {
        return std::nullopt;
    }
    const auto& of = gold.levels[static_cast<std::size_t>(level) - 1];
    const auto span = static_cast<std::size_t>(of.most - of.least) + 1;
    const auto amount = of.least + static_cast<int>(random(span));
    return CharacterItem{
        .number = static_cast<std::int32_t>(of.item), .special = amount, .flags = kIdentified};
}

std::vector<std::size_t> cellOrder(std::size_t cells, const ChestRandom& random) {
    std::vector<std::size_t> order(cells, 0);
    for (std::size_t k = 0; k < cells; ++k) {
        std::size_t at = random(cells);
        while (order[at] != 0) {
            at = (at + 1) % cells;
        }
        order[at] = k;
    }
    return order;
}

int levelOf(const ChestRules& rules, int slotLevel, int mapLevel, const ChestRandom& random) {
    if (slotLevel < 1 || std::cmp_greater(slotLevel, rules.levels.size())) {
        return slotLevel;
    }
    const auto& row = rules.levels[static_cast<std::size_t>(slotLevel) - 1];
    if (mapLevel < 0 || std::cmp_greater_equal(mapLevel, row.size())) {
        return slotLevel;
    }
    const auto& range = row[static_cast<std::size_t>(mapLevel)];
    return range[0] + static_cast<int>(random(static_cast<std::size_t>(range[1] - range[0]) + 1));
}

std::optional<CharacterItem> unheldArtifact(const ArtifactRules& artifacts,
                                            std::span<const std::int32_t> carried,
                                            const ChestRandom& random) {
    std::vector<std::int32_t> left;
    for (std::size_t i = 0; i < artifacts.count; ++i) {
        const auto number = artifacts.first + static_cast<std::int32_t>(i);
        if (std::ranges::find(carried, number) == carried.end()) {
            left.push_back(number);
        }
    }
    if (left.empty()) {
        return std::nullopt;
    }
    return CharacterItem{.number = left[random(left.size())]};
}

void chargeWand(const ChestRules& rules, CharacterItem& item, const ChestRandom& random) {
    if (item.number >= rules.firstWand && item.number <= rules.lastWand && item.charges == 0) {
        const auto span = static_cast<std::size_t>(rules.wandCharges[1] - rules.wandCharges[0]) + 1;
        item.charges = rules.wandCharges[0] + static_cast<int>(random(span));
        item.maxCharges = static_cast<std::uint8_t>(std::clamp(item.charges, 0, 0xFF));
    }
}

int disarmValue(const ChestRules::Traps& traps, SkillLevel disarm, const Character& character,
                std::span<const std::uint32_t> professions) {
    int value = disarm.level;
    const auto* cloak = character.equipped(EquipmentSlot::Cloak);
    if (whole(cloak) && among(traps.doublingCloaks, cloak->number)) {
        value *= 2;
    }
    const auto held = [&](EquipmentSlot slot) {
        const auto* item = character.equipped(slot);
        return whole(item) && among(traps.doublingHands, item->number);
    };
    if (held(EquipmentSlot::MainHand) || held(EquipmentSlot::OffHand)) {
        value *= 2;
    }
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto* item = character.equipped(static_cast<EquipmentSlot>(slot));
        if (whole(item) && among(traps.doublingSpecials, item->special)) {
            value *= 2;
            break;
        }
    }
    for (const auto& [profession, adds] : traps.hirelings) {
        if (std::ranges::find(professions, profession) != professions.end()) {
            value += adds;
        }
    }
    return value * traps.disarmTimes.at(masteryIndex(disarm.mastery));
}

bool disarms(const ChestRules::Traps& traps, int value, int lock, const ChestRandom& random) {
    if (value == 0) {
        return false;
    }
    const int rolled = static_cast<int>(random(static_cast<std::size_t>(traps.disarmRoll)));
    return value + rolled > lock * traps.lockTimes;
}

bool avoidsTrap(const ChestRules::Traps& traps, SkillLevel perception, const ChestRandom& random, int hired) {
    const int level = perception.level + hired;
    if (level <= 0) {
        return false;
    }
    const int value = level * traps.perceptionTimes.at(masteryIndex(perception.mastery));
    const int rolls = value + traps.avoidAdd;
    return std::cmp_greater_equal(random(static_cast<std::size_t>(rolls)), traps.avoidFrom);
}

int trapDamage(const ChestRules::Traps& traps, int dice, const ChestRandom& random) {
    int hurt = traps.damage;
    for (int i = 0; i < dice; ++i) {
        hurt += static_cast<int>(random(static_cast<std::size_t>(traps.die))) + 1;
    }
    return hurt;
}

float trapShare(const ChestRules::Traps& traps, float distance) noexcept {
    if (distance >= traps.reachesWithin) {
        return 0.0f;
    }
    if (distance <= traps.fullWithin) {
        return 1.0f;
    }
    const float ratio = traps.fullWithin / distance;
    return ratio * ratio;
}

} // namespace mm6r::rules
