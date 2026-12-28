#include "mm6r/rules/harm.h"

#include "mm6r/core/random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <type_traits>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

bool set(const Character& character, std::size_t condition) noexcept {
    return condition < character.conditions.size() && character.conditions.at(condition) != 0;
}

// Sets `condition` from `now` unless it is set already.
void begin(Character& character, std::size_t condition, std::int64_t now) noexcept {
    if (condition < character.conditions.size() && character.conditions.at(condition) == 0) {
        character.conditions.at(condition) = now;
    }
}

bool living(const HarmRules& rules, const Character& character) noexcept {
    return !set(character, rules.dead) && !set(character, rules.eradicated);
}

} // namespace

bool burstHurts(const HarmRules& rules, const Character& character) noexcept {
    return living(rules, character) && !set(character, rules.stoned);
}

namespace {

bool contains(const std::vector<std::int32_t>& list, std::int32_t value) {
    return std::ranges::find(list, value) != list.end();
}

} // namespace

Result<HarmRules> parseHarmRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto entry = root.find("harm");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", std::format("{}: harm", source));
    }
    const auto& h = *entry;
    std::string missing;
    const auto field = [&](const char* pointer) -> const nlohmann::json* {
        const nlohmann::json::json_pointer at(pointer);
        if (!h.contains(at)) {
            missing = missing.empty() ? pointer : missing;
            return nullptr;
        }
        return &h.at(at);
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
            !std::ranges::all_of(*value, [](const nlohmann::json& v) { return v.is_number_integer(); })) {
            missing = missing.empty() ? pointer : missing;
            return;
        }
        out = value->get<std::remove_reference_t<decltype(out)>>();
    };
    HarmRules out;
    integer("/asleep", out.asleep);
    integer("/unconscious", out.unconscious);
    integer("/dead", out.dead);
    integer("/stoned", out.stoned);
    integer("/eradicated", out.eradicated);
    integer("/armorBreaksAt", out.armorBreaksAt);
    list("/out", out.out);
    if (const auto* video = field("/partyDeath/video"); video != nullptr && video->is_string()) {
        out.deathVideo = video->get<std::string>();
    } else {
        missing = missing.empty() ? "/partyDeath/video" : missing;
    }
    integer("/partyDeath/sound", out.deathSound);
    integer("/partyDeath/days", out.deathDays);
    integer("/partyDeath/award", out.deathAward);
    integer("/partyDeath/hitPoints", out.deathHitPoints);
    if (const auto* loses = field("/partyDeath/losesGold"); loses != nullptr && loses->is_boolean()) {
        out.deathLosesGold = loses->get<bool>();
    } else {
        missing = missing.empty() ? "/partyDeath/losesGold" : missing;
    }
    if (const auto* map = field("/partyDeath/map"); map != nullptr && map->is_string()) {
        out.deathMap = map->get<std::string>();
    } else {
        missing = missing.empty() ? "/partyDeath/map" : missing;
    }
    if (const auto* at = field("/partyDeath/at");
        at != nullptr && at->is_array() && at->size() == 3 &&
        std::ranges::all_of(*at, [](const nlohmann::json& v) { return v.is_number_integer(); })) {
        out.deathAt = at->get<std::array<int, 3>>();
    } else {
        missing = missing.empty() ? "/partyDeath/at" : missing;
    }
    integer("/partyDeath/yaw", out.deathYaw);
    if (const auto* kept = field("/partyDeath/angelGoldKept");
        kept != nullptr && kept->is_array() && kept->size() == 3 &&
        std::ranges::all_of(*kept, [](const nlohmann::json& v) { return v.is_number_integer(); })) {
        out.deathAngelGoldKept = kept->get<std::array<int, 3>>();
    } else {
        missing = missing.empty() ? "/partyDeath/angelGoldKept" : missing;
    }
    integer("/items/minutes", out.itemMinutes);
    list("/items/regeneration/specials", out.regenerationSpecials);
    list("/items/regeneration/items", out.regenerationItems);
    list("/items/mana/specials", out.manaSpecials);
    list("/items/drain/items", out.drainItems);
    integer("/items/specialsBelow", out.specialsBelow);
    list("/items/recovery/specials", out.recoverySpecials);
    list("/items/recovery/items", out.recoveryItems);
    integer("/items/recovery/percent", out.recoveryPercent);
    integer("/drowning/seconds", out.drowningSeconds);
    integer("/drowning/percent", out.drowningPercent);
    integer("/resist/roll", out.resistRoll);
    integer("/resist/halvings", out.resistHalvings);
    integer("/resist/physical", out.physicalKind);
    if (const auto* kinds = field("/resist/kinds");
        kinds != nullptr && kinds->is_array() && std::ranges::all_of(*kinds, [](const nlohmann::json& pair) {
            return pair.is_array() && pair.size() == 2 && pair[0].is_number_integer() &&
                   pair[1].is_number_unsigned() && pair[1].get<std::size_t>() < 5;
        })) {
        for (const auto& pair : *kinds) {
            out.resistedKinds.emplace_back(pair[0].get<int>(), pair[1].get<std::size_t>());
        }
    } else {
        missing = missing.empty() ? "/resist/kinds" : missing;
    }
    if (!missing.empty()) {
        return makeError("a field is missing or of the wrong kind",
                         std::format("{}: harm{}", source, missing));
    }
    const auto condition = [](std::size_t c) { return c < kConditions; };
    if (!condition(out.asleep) || !condition(out.unconscious) || !condition(out.dead) ||
        !condition(out.eradicated) || !condition(out.stoned) || !std::ranges::all_of(out.out, condition) ||
        out.itemMinutes <= 0 || out.drowningSeconds <= 0 || out.deathDays < 0) {
        return makeError("conditions and positive times are required", std::format("{}: harm", source));
    }
    return out;
}

int resistedDamage(const HarmRules& rules, int kind, int amount, std::span<const int> resistances, int luck,
                   std::mt19937& random) {
    int resistance = 0;
    if (const auto found = std::ranges::find(rules.resistedKinds, kind, &std::pair<int, std::size_t>::first);
        found != rules.resistedKinds.end()) {
        resistance = found->second < resistances.size() ? resistances[found->second] : 0;
    } else if (kind != rules.physicalKind) {
        return amount; // a kind nothing resists
    }
    const int over = rules.resistRoll + resistance + luck;
    for (int i = 0; i < rules.resistHalvings && over > rules.resistRoll; ++i) {
        if (core::below(random, over) < rules.resistRoll) {
            break;
        }
        amount /= 2;
    }
    return amount;
}

Result<HarmRules> loadHarmRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseHarmRules(text.value(), file.generic_string());
}

bool harm(const HarmRules& rules, Character& character, int amount, int endurance, std::int64_t now) {
    if (rules.invulnerable) {
        return amount != 0;
    }
    const int before = character.hitPoints;
    if (rules.asleep < character.conditions.size()) {
        character.conditions.at(rules.asleep) = 0;
    }
    character.hitPoints -= amount;
    if (character.hitPoints < 1) {
        bool breaks = character.hitPoints <= rules.armorBreaksAt;
        if (character.hitPoints + endurance < 1) {
            if (!set(character, rules.dead)) {
                begin(character, rules.dead, now);
                breaks = true;
            }
        } else {
            begin(character, rules.unconscious, now);
        }
        const auto armor = character.equipment.at(static_cast<std::size_t>(EquipmentSlot::Armor));
        if (breaks && armor > 0 && static_cast<std::size_t>(armor) <= character.items.size()) {
            character.items.at(static_cast<std::size_t>(armor) - 1).flags |= kBroken;
        }
    }
    return character.hitPoints != before;
}

void checkHitPoints(const HarmRules& rules, Character& character, int fullHitPoints, std::int64_t now) {
    if (character.hitPoints <= -fullHitPoints && !set(character, rules.dead)) {
        begin(character, rules.dead, now);
    } else if (character.hitPoints < 1) {
        begin(character, rules.unconscious, now);
    }
}

bool outOfAction(const HarmRules& rules, const Character& character) noexcept {
    return std::ranges::any_of(rules.out, [&](std::size_t c) { return set(character, c); });
}

PartyState wakeOrDie(const HarmRules& rules, std::span<Character> party) {
    if (party.empty() ||
        !std::ranges::all_of(party, [&](const Character& c) { return outOfAction(rules, c); })) {
        return PartyState::Fine;
    }
    for (auto& character : party) {
        if (set(character, rules.asleep)) {
            character.conditions.at(rules.asleep) = 0;
            return PartyState::Woke;
        }
    }
    return PartyState::Died;
}

void raiseParty(const HarmRules& rules, std::span<Character> party) {
    for (auto& character : party) {
        character.conditions = {};
        character.hitPoints = rules.deathHitPoints;
    }
}

std::int64_t goldAfterDeath(const HarmRules& rules, std::int64_t gold, int angelMastery) noexcept {
    if (angelMastery >= 1 && angelMastery <= 3) {
        const int kept = rules.deathAngelGoldKept.at(static_cast<std::size_t>(angelMastery) - 1);
        return gold - (gold * (100 - kept) / 100);
    }
    return rules.deathLosesGold ? 0 : gold;
}

WornEffects wornEffects(const HarmRules& rules, const Character& character) noexcept {
    WornEffects out;
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto* item = character.equipped(static_cast<EquipmentSlot>(slot));
        if (item == nullptr || (item->flags & kBroken) != 0) {
            continue;
        }
        if (item->number < rules.specialsBelow) {
            out.regeneration = out.regeneration || contains(rules.regenerationSpecials, item->special);
            out.mana = out.mana || contains(rules.manaSpecials, item->special);
        } else {
            out.regeneration = out.regeneration || contains(rules.regenerationItems, item->number);
            out.drain = out.drain || contains(rules.drainItems, item->number);
        }
    }
    return out;
}

std::vector<WornPower> wornPowers(const HarmRules& rules, const CombatRules& combat,
                                  const data::ItemTable& items, const Character& character) {
    using Kind = WornPower::Kind;
    std::vector<WornPower> out;
    // Of a kind that works once, the first counts.
    const auto once = [&out](WornPower power) {
        const auto first =
            std::ranges::find_if(out, [&](const WornPower& p) { return p.kind == power.kind && p.counts; });
        if (first != out.end()) {
            power.counts = false;
            power.over = first->slot;
        }
        out.push_back(std::move(power));
    };
    const auto bears = [](const CombatRules::Bearers& bearers, const CharacterItem& item) {
        return bearers.items.contains(item.number) || bearers.specials.contains(item.special);
    };
    const auto slowest = slowestWeapon(combat, items, character);
    for (std::size_t s = 0; s < kEquipmentSlots; ++s) {
        const auto slot = static_cast<EquipmentSlot>(s);
        const auto* item = character.equipped(slot);
        if (item == nullptr || (item->flags & kBroken) != 0) {
            continue;
        }
        const bool special = item->number < rules.specialsBelow;
        if (special ? contains(rules.regenerationSpecials, item->special)
                    : contains(rules.regenerationItems, item->number)) {
            once({.kind = Kind::Regeneration, .slot = slot});
        }
        if (special && contains(rules.manaSpecials, item->special)) {
            once({.kind = Kind::Mana, .slot = slot});
        }
        if (!special && contains(rules.drainItems, item->number)) {
            once({.kind = Kind::Drain, .slot = slot});
        }
        if (contains(rules.recoverySpecials, item->special) || contains(rules.recoveryItems, item->number)) {
            once({.kind = Kind::Recovery, .slot = slot, .least = rules.recoveryPercent});
        }
        const bool weapon =
            slot == EquipmentSlot::MainHand || slot == EquipmentSlot::OffHand || slot == EquipmentSlot::Bow;
        if (!weapon) {
            continue;
        }
        if (bears(combat.swift, *item)) {
            const bool counts = slot == EquipmentSlot::Bow || slot == slowest;
            out.push_back({.kind = Kind::Swift,
                           .slot = slot,
                           .counts = counts,
                           .over = counts ? std::nullopt : slowest,
                           .least = combat.swiftRecovery});
        }
        for (const auto* powers : {&combat.itemPowers, &combat.specialPowers}) {
            const auto key = powers == &combat.itemPowers ? item->number : item->special;
            if (const auto found = powers->find(key); found != powers->end()) {
                const auto& power = found->second;
                auto kind = Kind::Element;
                if (power.drains) {
                    kind = Kind::Drains;
                } else if (power.force) {
                    kind = Kind::Force;
                }
                out.push_back({.kind = kind,
                               .slot = slot,
                               .element = power.element,
                               .least = power.least,
                               .most = power.most});
            }
        }
        for (const auto* slays : {&combat.slayItems, &combat.slaySpecials}) {
            const auto key = slays == &combat.slayItems ? item->number : item->special;
            if (const auto found = slays->find(key); found != slays->end()) {
                out.push_back(
                    {.kind = Kind::Slays, .slot = slot, .least = combat.slayTimes, .kinds = found->second});
            }
        }
        if (slot == EquipmentSlot::Bow && bears(combat.explosion.bearers, *item)) {
            out.push_back({.kind = Kind::Explodes, .slot = slot});
        }
    }
    return out;
}

int recoveryRate(const HarmRules& rules, const Character& character) noexcept {
    constexpr int kWhole = 100;
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto* item = character.equipped(static_cast<EquipmentSlot>(slot));
        if (item != nullptr && (item->flags & kBroken) == 0 &&
            (contains(rules.recoverySpecials, item->special) ||
             contains(rules.recoveryItems, item->number))) {
            return kWhole + rules.recoveryPercent;
        }
    }
    return kWhole;
}

void wornStep(const HarmRules& rules, Character& character, int fullHitPoints, int fullSpellPoints,
              int endurance, std::int64_t now) {
    const auto worn = wornEffects(rules, character);
    if (worn.regeneration && living(rules, character)) {
        character.hitPoints = std::min(character.hitPoints + 1, fullHitPoints);
        if (character.hitPoints > 0 && rules.unconscious < character.conditions.size()) {
            character.conditions.at(rules.unconscious) = 0;
        }
    }
    if (worn.mana) {
        character.spellPoints = std::min(character.spellPoints + 1, fullSpellPoints);
    }
    if (worn.drain && living(rules, character) && !rules.invulnerable) {
        character.hitPoints -= 1;
        if (character.hitPoints < 0) {
            begin(character, rules.unconscious, now);
        }
        if (character.hitPoints + endurance < 1) {
            begin(character, rules.dead, now);
        }
    }
}

} // namespace mm6r::rules
