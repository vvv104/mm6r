#include "mm6r/game/action_log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <ctime>

namespace mm6r::game {

namespace {

// The parameters each action writes; tools/mm6log/actions.json uses no
// other (its test). `character` is the index in the party, from 0.
const std::vector<ActionInfo>& infos() {
    static const std::vector<ActionInfo> table{
        {Action::NewGame, "newGame", {"year", "month", "day", "gold", "food"}},
        {Action::CharacterCreated,
         "characterCreated",
         {"character", "name", "face", "class", "tier", "stats", "skills", "items"}},
        {Action::Joined, "joined", {"gold", "bank", "food", "reputation", "quests"}},
        {Action::CharacterState,
         "characterState",
         {"character", "name", "face", "class", "tier", "level", "experience", "stats", "skills", "items"}},
        {Action::Saved, "saved", {"file", "name"}},
        {Action::Loaded, "loaded", {"name"}},
        {Action::Map, "map", {"from"}},
        {Action::EnterHouse, "enterHouse", {"house"}},
        {Action::Topic, "topic", {"topic", "npc"}},
        {Action::Buy, "buy", {"character", "item", "price", "house"}},
        {Action::Sell, "sell", {"character", "item", "price", "house"}},
        {Action::Identify, "identify", {"character", "item", "price", "house", "source"}},
        {Action::Repair, "repair", {"character", "item", "price", "house", "source"}},
        {Action::JoinGuild, "joinGuild", {"house", "price", "award", "npc"}},
        {Action::LearnSkill, "learnSkill", {"character", "skill", "mastery", "price"}},
        {Action::Train, "train", {"character", "level", "levels", "price"}},
        {Action::QuestTaken, "questTaken", {"quest"}},
        {Action::QuestDone, "questDone", {"quest"}},
        {Action::Award, "award", {"character", "award"}},
        {Action::Gold, "gold", {"amount", "source"}},
        {Action::Experience, "experience", {"character", "amount", "amounts"}},
        {Action::Reputation, "reputation", {"amount"}},
        {Action::ItemGiven, "itemGiven", {"item"}},
        {Action::ItemTaken, "itemTaken", {"item"}},
        {Action::Hit, "hit", {"character", "monster", "kind", "item", "spell", "damage", "killed"}},
        {Action::Hurt, "hurt", {"character", "damage", "element", "source", "monster", "kind"}},
        {Action::Condition, "condition", {"character", "condition"}},
        {Action::PickUp, "pickUp", {"character", "item", "source"}},
        {Action::Use, "use", {"character", "item"}},
        {Action::Cast, "cast", {"character", "spell", "item"}},
        {Action::Rest, "rest", {"minutes", "heal"}},
        {Action::Travel, "travel", {"house", "to", "days", "price"}},
        {Action::Temple, "temple", {"character", "service", "price", "house", "reputation"}},
        {Action::Tavern, "tavern", {"service", "price", "house"}},
        {Action::Bank, "bank", {"amount"}},
        {Action::Street, "street", {"way", "price", "reputation"}},
        {Action::Food, "food", {"amount", "source"}},
        {Action::Expired, "expired", {}},
        {Action::Event, "event", {"event", "global", "decoration"}},
        {Action::NewDay, "newDay", {}},
        {Action::MissedRest, "missedRest", {"days"}},
        {Action::Drain, "drain", {"spell"}},
        {Action::Fall, "fall", {"height"}},
        {Action::Drown, "drown", {}},
        {Action::Worn, "worn", {}},
        {Action::Conditions, "conditions", {}},
        {Action::PartyDied, "partyDied", {}},
        {Action::Special, "special", {"character"}},
        {Action::MonsterSpells, "monsterSpells", {}},
        {Action::ScriptSpells, "scriptSpells", {}},
        {Action::Story, "story", {}},
        {Action::Walked, "walked", {"days"}},
        {Action::Arrived, "arrived", {"to", "days"}},
        {Action::Healed, "healed", {"why"}},
        {Action::Woke, "woke", {}},
        {Action::Prison, "prison", {}},
        {Action::LearnSpell, "learnSpell", {"character", "spell", "item"}},
        {Action::Bounty, "bounty", {"house", "kind", "answer"}},
        {Action::Mix, "mix", {"character", "poured", "into", "item", "spoilt"}},
    };
    return table;
}

nlohmann::ordered_json valueJson(const ActionValue& value) {
    return std::visit([](const auto& v) { return nlohmann::ordered_json(v); }, value);
}

std::optional<ActionValue> valueOf(const nlohmann::json& json) {
    if (json.is_number_integer()) {
        return ActionValue(json.get<std::int64_t>());
    }
    if (json.is_string()) {
        return ActionValue(json.get<std::string>());
    }
    if (json.is_array() &&
        std::ranges::all_of(json, [](const nlohmann::json& n) { return n.is_number_integer(); })) {
        return ActionValue(json.get<std::vector<std::int64_t>>());
    }
    return std::nullopt;
}

std::optional<ActionEntry> readEntry(const nlohmann::json& line) {
    if (!line.is_object() || !line.contains("action") || !line["action"].is_string()) {
        return std::nullopt;
    }
    const auto action = actionNamed(line["action"].get<std::string>());
    if (!action) {
        return std::nullopt;
    }
    ActionEntry entry{.action = *action};
    if (const auto host = line.find("host"); host != line.end() && host->is_string()) {
        entry.host = host->get<std::string>();
    }
    if (const auto ticks = line.find("ticks"); ticks != line.end() && ticks->is_number_unsigned()) {
        entry.ticks = ticks->get<std::uint64_t>();
    }
    if (const auto map = line.find("map"); map != line.end() && map->is_string()) {
        entry.map = map->get<std::string>();
    }
    if (const auto at = line.find("at");
        at != line.end() && at->is_array() && at->size() == 3 &&
        std::ranges::all_of(*at, [](const auto& n) { return n.is_number(); })) {
        entry.at = {(*at)[0].get<float>(), (*at)[1].get<float>(), (*at)[2].get<float>()};
    }
    if (const auto params = line.find("params"); params != line.end() && params->is_object()) {
        for (const auto& [name, json] : params->items()) {
            if (auto value = valueOf(json)) {
                entry.params.emplace_back(name, std::move(*value));
            }
        }
        // As the action declares them, not as JSON orders the keys.
        const auto& order = actionInfo(*action).params;
        std::ranges::stable_sort(entry.params, {}, [&order](const auto& param) {
            return std::ranges::distance(order.begin(), std::ranges::find(order, param.first));
        });
    }
    if (const auto changes = line.find("changes"); changes != line.end() && changes->is_object()) {
        for (const auto& [name, json] : changes->items()) {
            if (json.is_number_integer()) {
                entry.changes[name] = json.get<std::int64_t>();
            }
        }
    }
    return entry;
}

} // namespace

std::span<const ActionInfo> actionInfos() {
    return infos();
}

const ActionInfo& actionInfo(Action action) {
    return infos().at(static_cast<std::size_t>(action));
}

std::optional<Action> actionNamed(std::string_view name) {
    const auto& table = infos();
    const auto found = std::ranges::find(table, name, &ActionInfo::name);
    return found != table.end() ? std::optional(found->action) : std::nullopt;
}

std::string hostTime() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::array<char, 32> text{};
    const auto size = std::strftime(text.data(), text.size(), "%Y-%m-%d %H:%M:%S", &local);
    return {text.data(), size};
}

PartyState stateOfLog(std::span<const ActionEntry> entries, std::int64_t ticks) {
    PartyState state;
    for (const auto& entry : entries) {
        if (std::cmp_greater(entry.ticks, ticks)) {
            break;
        }
        applyChanges(state, entry.changes);
    }
    return stateAt(std::move(state), ticks);
}

std::uint64_t logHash(std::string_view text) noexcept {
    constexpr std::uint64_t kBasis = 14695981039346656037ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    std::uint64_t hash = kBasis;
    for (const char c : text) {
        hash = (hash ^ static_cast<std::uint8_t>(c)) * kPrime;
    }
    return hash;
}

PartyState stateOfLogText(std::string_view text, std::int64_t ticks) {
    PartyState state;
    std::size_t start = 0;
    while (start < text.size()) {
        auto end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        const auto line = nlohmann::json::parse(text.substr(start, end - start), nullptr,
                                                /*allow_exceptions=*/false);
        if (const auto entry = readEntry(line)) {
            if (std::cmp_greater(entry->ticks, ticks)) {
                break;
            }
            applyChanges(state, entry->changes);
        }
        start = end + 1;
    }
    return stateAt(std::move(state), ticks);
}

std::string writeActionLog(std::span<const ActionEntry> entries) {
    std::string out;
    for (const auto& entry : entries) {
        nlohmann::ordered_json line;
        line["action"] = actionInfo(entry.action).name;
        line["host"] = entry.host;
        line["ticks"] = entry.ticks;
        line["map"] = entry.map;
        line["at"] = {entry.at.x, entry.at.y, entry.at.z};
        nlohmann::ordered_json params = nlohmann::ordered_json::object();
        for (const auto& [name, value] : entry.params) {
            params[name] = valueJson(value);
        }
        line["params"] = std::move(params);
        if (!entry.changes.empty()) {
            line["changes"] = entry.changes;
        }
        out += line.dump();
        out += '\n';
    }
    return out;
}

std::vector<ActionEntry> readActionLog(std::string_view text) {
    std::vector<ActionEntry> entries;
    std::size_t start = 0;
    while (start < text.size()) {
        auto end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        const auto line = nlohmann::json::parse(text.substr(start, end - start), nullptr,
                                                /*allow_exceptions=*/false);
        if (auto entry = readEntry(line)) {
            entries.push_back(std::move(*entry));
        }
        start = end + 1;
    }
    return entries;
}

} // namespace mm6r::game
