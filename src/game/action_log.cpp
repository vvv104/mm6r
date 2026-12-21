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
        {.action = Action::NewGame, .name = "newGame", .params = {"year", "month", "day", "gold", "food"}},
        {.action = Action::CharacterCreated,
         .name = "characterCreated",
         .params = {"character", "name", "face", "class", "tier", "stats", "skills", "items"}},
        {.action = Action::Joined,
         .name = "joined",
         .params = {"gold", "bank", "food", "reputation", "quests"}},
        {.action = Action::CharacterState,
         .name = "characterState",
         .params = {"character", "name", "face", "class", "tier", "level", "experience", "stats", "skills",
                    "items"}},
        {.action = Action::Saved, .name = "saved", .params = {"file", "name"}},
        {.action = Action::Loaded, .name = "loaded", .params = {"name"}},
        {.action = Action::Map, .name = "map", .params = {"from"}},
        {.action = Action::EnterHouse, .name = "enterHouse", .params = {"house"}},
        {.action = Action::Topic, .name = "topic", .params = {"topic", "npc"}},
        {.action = Action::Buy, .name = "buy", .params = {"character", "item", "price", "house"}},
        {.action = Action::Sell, .name = "sell", .params = {"character", "item", "price", "house"}},
        {.action = Action::Identify,
         .name = "identify",
         .params = {"character", "item", "price", "house", "source"}},
        {.action = Action::Repair,
         .name = "repair",
         .params = {"character", "item", "price", "house", "source"}},
        {.action = Action::JoinGuild, .name = "joinGuild", .params = {"house", "price", "award", "npc"}},
        {.action = Action::LearnSkill,
         .name = "learnSkill",
         .params = {"character", "skill", "mastery", "price"}},
        {.action = Action::Train, .name = "train", .params = {"character", "level", "levels", "price"}},
        {.action = Action::QuestTaken, .name = "questTaken", .params = {"quest"}},
        {.action = Action::QuestDone, .name = "questDone", .params = {"quest"}},
        {.action = Action::Award, .name = "award", .params = {"character", "award"}},
        {.action = Action::Gold, .name = "gold", .params = {"amount", "source"}},
        {.action = Action::Experience, .name = "experience", .params = {"character", "amount", "amounts"}},
        {.action = Action::Reputation, .name = "reputation", .params = {"amount"}},
        {.action = Action::ItemGiven, .name = "itemGiven", .params = {"item"}},
        {.action = Action::ItemTaken, .name = "itemTaken", .params = {"item"}},
        {.action = Action::Hit,
         .name = "hit",
         .params = {"character", "monster", "kind", "item", "spell", "damage", "killed"}},
        {.action = Action::Hurt,
         .name = "hurt",
         .params = {"character", "damage", "element", "source", "monster", "kind"}},
        {.action = Action::Condition, .name = "condition", .params = {"character", "condition"}},
        {.action = Action::PickUp, .name = "pickUp", .params = {"character", "item", "source"}},
        {.action = Action::Use, .name = "use", .params = {"character", "item"}},
        {.action = Action::Cast, .name = "cast", .params = {"character", "spell", "item"}},
        {.action = Action::Rest, .name = "rest", .params = {"minutes", "heal"}},
        {.action = Action::Travel, .name = "travel", .params = {"house", "to", "days", "price"}},
        {.action = Action::Temple,
         .name = "temple",
         .params = {"character", "service", "price", "house", "reputation"}},
        {.action = Action::Tavern, .name = "tavern", .params = {"service", "price", "house"}},
        {.action = Action::Bank, .name = "bank", .params = {"amount"}},
        {.action = Action::Street, .name = "street", .params = {"way", "price", "reputation"}},
        {.action = Action::Food, .name = "food", .params = {"amount", "source"}},
        {.action = Action::Expired, .name = "expired", .params = {}},
        {.action = Action::Event, .name = "event", .params = {"event", "global", "decoration"}},
        {.action = Action::NewDay, .name = "newDay", .params = {}},
        {.action = Action::MissedRest, .name = "missedRest", .params = {"days"}},
        {.action = Action::Drain, .name = "drain", .params = {"spell"}},
        {.action = Action::Fall, .name = "fall", .params = {"height"}},
        {.action = Action::Drown, .name = "drown", .params = {}},
        {.action = Action::Worn, .name = "worn", .params = {}},
        {.action = Action::Conditions, .name = "conditions", .params = {}},
        {.action = Action::PartyDied, .name = "partyDied", .params = {}},
        {.action = Action::Special, .name = "special", .params = {"character"}},
        {.action = Action::MonsterSpells, .name = "monsterSpells", .params = {}},
        {.action = Action::ScriptSpells, .name = "scriptSpells", .params = {}},
        {.action = Action::Story, .name = "story", .params = {}},
        {.action = Action::Walked, .name = "walked", .params = {"days"}},
        {.action = Action::Arrived, .name = "arrived", .params = {"to", "days"}},
        {.action = Action::Healed, .name = "healed", .params = {"why"}},
        {.action = Action::Woke, .name = "woke", .params = {}},
        {.action = Action::Prison, .name = "prison", .params = {}},
        {.action = Action::LearnSpell, .name = "learnSpell", .params = {"character", "spell", "item"}},
        {.action = Action::Bounty, .name = "bounty", .params = {"house", "kind", "answer"}},
        {.action = Action::Mix, .name = "mix", .params = {"character", "poured", "into", "item", "spoilt"}},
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
