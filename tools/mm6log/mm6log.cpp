#include "mm6r/tools/mm6log.h"

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/save_file.h"
#include "mm6r/rules/ruleset.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <variant>

namespace mm6r::tools {

namespace {

constexpr std::string_view kLogFile = "mm6r-log.jsonl";

std::optional<std::string> readFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::optional<std::filesystem::path> dataDir(std::optional<std::string_view> given) {
    if (given) {
        return std::filesystem::path(*given);
    }
    std::string value;
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&buffer, &length, "MM6R_DATA_PATH") == 0 && buffer != nullptr) {
        value = buffer;
    }
    std::free(buffer);
#else
    if (const char* env = std::getenv("MM6R_DATA_PATH")) {
        value = env;
    }
#endif
    if (value.empty()) {
        return std::nullopt;
    }
    return std::filesystem::path(value);
}

// GLOBAL.TXT: the masteries as the game's spell card names them (Basic,
// Expert, Master; read from the exe, as in_game.cpp has them).
constexpr std::array<std::size_t, 3> kMasteryTexts{431, 433, 432};

// The names the game's data gives the numbers of the log, and what the log
// has told so far: the characters' names, the house the party is in.
class Namer {
public:
    std::optional<game::LodMapSource> maps;
    std::optional<assets::AssetCatalog> catalog;
    std::optional<rules::Ruleset> rules;
    std::map<std::int64_t, std::string> characters;
    std::int64_t house = 0;

    // What the entry tells of the names, before its text.
    void learn(const game::ActionEntry& entry) {
        const auto* const who = paramOf(entry, "character");
        const auto* const name = paramOf(entry, "name");
        if (who != nullptr && name != nullptr) {
            if (const auto* n = std::get_if<std::int64_t>(who)) {
                if (const auto* text = std::get_if<std::string>(name)) {
                    characters[*n] = *text;
                }
            }
        }
        if (entry.action == game::Action::EnterHouse) {
            if (const auto* number = paramOf(entry, "house")) {
                house = std::get_if<std::int64_t>(number) != nullptr ? std::get<std::int64_t>(*number) : 0;
            }
        } else if (entry.action == game::Action::Map || entry.action == game::Action::Loaded ||
                   entry.action == game::Action::Joined || entry.action == game::Action::NewGame) {
            house = 0;
        }
    }

    [[nodiscard]] std::string mapName(std::string_view file) const {
        if (catalog) {
            if (const auto name = catalog->mapStats().nameOf(file)) {
                return std::string(*name);
            }
        }
        return std::string(file);
    }

    [[nodiscard]] std::string name(const game::ActionEntry& entry, std::string_view param,
                                   const game::ActionValue& value) const {
        if (const auto* text = std::get_if<std::string>(&value)) {
            if (param == "service") {
                return *text == "donate" ? "donated to" : "was healed in";
            }
            if (param == "source" &&
                (entry.action == game::Action::Gold || entry.action == game::Action::Food ||
                 entry.action == game::Action::PickUp)) {
                return *text == "talk" ? std::string("a talk") : "the " + *text;
            }
            return param == "to" || param == "from" ? mapName(*text) : *text;
        }
        if (const auto* list = std::get_if<std::vector<std::int64_t>>(&value)) {
            // By character: "Roderick 14, Alexis 14".
            std::string joined;
            for (std::size_t c = 0; c < list->size(); ++c) {
                joined += joined.empty() ? "" : ", ";
                joined += characterName(static_cast<std::int64_t>(c)) + " " + std::to_string((*list)[c]);
            }
            return joined;
        }
        const auto n = std::get<std::int64_t>(value);
        if (param == "character") {
            return characterName(n);
        }
        if (param == "event") {
            return eventName(entry, n);
        }
        if (param == "amount") {
            return std::format("{:+}", n);
        }
        if (param == "damage" && entry.action == game::Action::Hurt) {
            return std::format("{} hit point{}", n, n == 1 ? "" : "s");
        }
        if (param == "reputation" &&
            (entry.action == game::Action::Temple || entry.action == game::Action::Street)) {
            return n != 0 ? std::format("{:+}", n) : std::string();
        }
        if (param == "spoilt") {
            return n != 0 ? "spoilt, a burst" : "";
        }
        if (param == "poured" || param == "into") {
            return name(entry, "item", value);
        }
        if (param == "killed") {
            return n != 0 ? ", killed" : "";
        }
        if (param == "heal") {
            return n != 0 ? " and heal" : "";
        }
        if (param == "class") {
            const auto* tier = paramOf(entry, "tier");
            const auto row = (static_cast<std::size_t>(n) * 3) +
                             (tier != nullptr ? static_cast<std::size_t>(std::get<std::int64_t>(*tier)) : 0);
            if (maps && row < maps->classNames().size()) {
                return maps->classNames()[row];
            }
            return std::to_string(n);
        }
        if (param == "mastery") {
            if (maps && n >= 1 && n <= 3) {
                return std::string(maps->text().at(kMasteryTexts.at(static_cast<std::size_t>(n) - 1)));
            }
            return std::to_string(n);
        }
        if (param == "skill" && rules && maps && n >= 0 &&
            std::cmp_less(n, rules->characters.skills.size())) {
            const auto& skill = rules->characters.skills[static_cast<std::size_t>(n)];
            return skill.nameText != 0
                       ? std::string(maps->text().at(static_cast<std::size_t>(skill.nameText)))
                       : skill.key;
        }
        if (param == "condition" && rules && maps && n >= 0 &&
            std::cmp_less(n, rules->characters.conditions.size())) {
            const auto& condition = rules->characters.conditions[static_cast<std::size_t>(n)];
            return condition.nameText != 0
                       ? std::string(maps->text().at(static_cast<std::size_t>(condition.nameText)))
                       : condition.key;
        }
        if (param == "npc") {
            if (n > 0 && maps) {
                if (const auto* npc = maps->npcs().find(static_cast<std::uint32_t>(n))) {
                    return npc->name;
                }
            }
            // The proprietor of the house the party is in.
            if (const auto* here = houseOf(house); here != nullptr && !here->owner.empty()) {
                return here->owner;
            }
            return n > 0 ? std::format("person {}", n) : "the proprietor";
        }
        if (n <= 0) {
            return param == "item" || param == "spell" ? std::string() : std::to_string(n);
        }
        const auto number = static_cast<std::uint32_t>(n);
        if (maps) {
            if (param == "item") {
                if (const auto* item = maps->items().find(static_cast<std::int32_t>(n))) {
                    return item->name;
                }
            } else if (param == "house") {
                if (const auto* here = houseOf(n)) {
                    return houseName(*here);
                }
            } else if (param == "spell") {
                if (const auto* spell = maps->spells().find(number)) {
                    return spell->name;
                }
            } else if (param == "quest") {
                return std::string(maps->quests().at(number));
            } else if (param == "topic") {
                return std::string(maps->topics().at(number));
            } else if (param == "award") {
                return std::string(maps->awards().at(number));
            }
        }
        if (param == "kind" && catalog) {
            if (const auto* kind = catalog->monsterKinds().byNumber(static_cast<int>(n))) {
                return kind->name;
            }
        }
        return std::to_string(n);
    }

    // What `changes` (an entry's) did, in words: "gold 1200, quest: ...,
    // Roderick hp 20"; at most a few, the rest counted.
    [[nodiscard]] std::string changesText(const game::PartyState& changes) const {
        constexpr std::size_t kMost = 6;
        std::vector<std::string> said;
        for (const auto& [key, value] : changes) {
            if (auto text = changeText(key, value); !text.empty() && !text.ends_with(' ')) {
                said.push_back(std::move(text));
            }
        }
        std::string out;
        for (std::size_t i = 0; i < said.size() && i < kMost; ++i) {
            out += (i == 0 ? "" : ", ") + said[i];
        }
        if (said.size() > kMost) {
            out += std::format(" and {} more", said.size() - kMost);
        }
        return out;
    }

private:
    [[nodiscard]] std::string changeText(std::string_view key, std::int64_t value) const {
        const auto numberAfter = [](std::string_view rest) {
            std::int64_t n = 0;
            const auto end = rest.find('.');
            const auto digits = rest.substr(0, end);
            (void)std::from_chars(digits.data(), digits.data() + digits.size(), n);
            return n;
        };
        if (key.starts_with("quest.")) {
            const auto quest = numberAfter(key.substr(6));
            const auto text = maps ? std::string(maps->quests().at(static_cast<std::size_t>(quest)))
                                   : std::to_string(quest);
            return (value != 0 ? "quest: " : "quest over: ") + (text.empty() ? std::to_string(quest) : text);
        }
        if (key.starts_with("buff.")) {
            return buffChange(key.substr(5), value, rules ? &rules->characters.buffs.party : nullptr,
                              "the party", true);
        }
        if (key.starts_with("autonote.")) {
            return value != 0 ? "a note in the book" : "a note gone";
        }
        if (key.starts_with("item.")) {
            const auto item = numberAfter(key.substr(5));
            const auto* known = maps ? maps->items().find(static_cast<std::int32_t>(item)) : nullptr;
            const auto name = known != nullptr ? known->name : std::format("item {}", item);
            return value != 0 ? std::format("{} x{}", name, value) : std::format("no {}", name);
        }
        if (key.starts_with('c') && key.size() > 2 && key[2] == '.') {
            return characterName(key[1] - '0') + " " + characterChange(key.substr(3), value);
        }
        return std::string(key) + " " + std::to_string(value);
    }

    // A change of a character's: its statistics, spells and conditions named.
    [[nodiscard]] std::string characterChange(std::string_view key, std::int64_t value) const {
        // The statistics in the order of rules::Statistic.
        constexpr std::array<std::string_view, rules::kStatistics> kStatistics{
            "Might", "Intellect", "Personality", "Endurance", "Accuracy", "Speed", "Luck"};
        const auto numberIn = [key](std::size_t from) {
            std::size_t n = 0;
            (void)std::from_chars(key.data() + from, key.data() + key.size(), n);
            return n;
        };
        if (key.starts_with("buff.")) {
            return buffChange(key.substr(5), value, rules ? &rules->characters.buffs.character : nullptr, "",
                              false);
        }
        if (key.starts_with("statBonus.")) {
            const auto n = numberIn(10);
            return std::string(n < kStatistics.size() ? kStatistics.at(n) : key) + " bonus " +
                   std::to_string(value);
        }
        if (key.starts_with("stat.")) {
            const auto n = numberIn(5);
            return std::string(n < kStatistics.size() ? kStatistics.at(n) : key) + " " +
                   std::to_string(value);
        }
        if (key.starts_with("spell.")) {
            const auto spell = static_cast<std::int64_t>(numberIn(6));
            return (value != 0 ? "knows " : "forgot ") + name({}, "spell", spell);
        }
        if (key.starts_with("condition.")) {
            const auto condition = static_cast<std::int64_t>(numberIn(10));
            return name({}, "condition", condition) + (value != 0 ? "" : " no more");
        }
        return std::string(key) + " " + std::to_string(value);
    }

    // A spell on the party or a character: "buff.<slot>.<field>"; told by
    // its end only ("fly until day 2 10:30", "fly ended"), the rest
    // left out; the spell named by the one that lays it (`party`: on the
    // party's slots).
    [[nodiscard]] std::string buffChange(std::string_view key, std::int64_t value,
                                         const std::vector<std::string>* slots, std::string_view on,
                                         bool party) const {
        const auto dot = key.find('.');
        std::size_t slot = 0;
        const auto head = key.substr(0, dot);
        (void)std::from_chars(std::to_address(head.begin()), std::to_address(head.end()), slot);
        const auto field = dot == std::string_view::npos ? std::string_view() : key.substr(dot + 1);
        std::string spell =
            slots != nullptr && slot < slots->size() ? (*slots)[slot] : std::format("spell {}", slot);
        if (rules && maps) {
            for (const auto& [number, enchantment] : rules->casting.enchantments) {
                if (enchantment.party == party &&
                    std::ranges::find(enchantment.slots, slot) != enchantment.slots.end()) {
                    if (const auto* known = maps->spells().find(static_cast<std::uint32_t>(number))) {
                        spell = known->name;
                    }
                    break;
                }
            }
        }
        const std::string where = on.empty() ? std::string() : " on " + std::string(on);
        if (field != "expires") {
            return {};
        }
        return value != 0
                   ? std::format("{}{} until {}", spell, where, gameTime(static_cast<std::uint64_t>(value)))
                   : std::format("{}{} ended", spell, where);
    }

    // An event by what the game shows of it: one of global.evt by its
    // topic, one of the map by its hint; else by the decoration that ran it
    // (its description), else by its number.
    [[nodiscard]] std::string eventName(const game::ActionEntry& entry, std::int64_t event) const {
        std::optional<std::string> named;
        if (paramOf(entry, "global") != nullptr) {
            if (maps && event > 0) {
                if (const auto topic = maps->topics().at(static_cast<std::size_t>(event)); !topic.empty()) {
                    named = std::string(topic);
                }
            }
        } else {
            named = eventHint(entry.map, event);
        }
        if (const auto* decoration = paramOf(entry, "decoration"); !named && decoration != nullptr && maps) {
            const auto* name = std::get_if<std::string>(decoration);
            if (const auto* kind = name != nullptr ? maps->decorations().find(*name) : nullptr;
                kind != nullptr && !kind->description.empty()) {
                named = kind->description;
            }
        }
        return named.value_or(std::format("event {}", event));
    }

    // What the game shows of event `event` of map `file` pointed at: the
    // first hint of its steps, from the map's strings.
    [[nodiscard]] std::optional<std::string> eventHint(const std::string& file, std::int64_t event) const {
        if (!maps || file.size() < 4) {
            return std::nullopt;
        }
        auto found = m_scripts.find(file);
        if (found == m_scripts.end()) {
            std::string name = file.substr(0, file.size() - 4);
            std::ranges::transform(name, name.begin(), [](char c) {
                return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            });
            auto script = maps->script(name);
            found = m_scripts.emplace(file, script ? std::optional(std::move(script).value()) : std::nullopt)
                        .first;
        }
        if (!found->second) {
            return std::nullopt;
        }
        const auto& script = *found->second;
        for (const auto& step : script.events.event(static_cast<std::uint16_t>(event))) {
            if (step.op == static_cast<std::uint8_t>(data::EvtOp::Hint) && !step.args.empty()) {
                const auto text = static_cast<std::size_t>(step.args[0]);
                if (text < script.strings.size() && !script.strings[text].empty()) {
                    return script.strings[text];
                }
            }
        }
        return std::nullopt;
    }

    mutable std::map<std::string, std::optional<game::MapScript>> m_scripts;

    static const game::ActionValue* paramOf(const game::ActionEntry& entry, std::string_view name) {
        const auto found = std::ranges::find(entry.params, name, &game::ActionParams::value_type::first);
        return found != entry.params.end() ? &found->second : nullptr;
    }

    [[nodiscard]] std::string characterName(std::int64_t n) const {
        if (n < 0) {
            return "the party";
        }
        const auto name = characters.find(n);
        return name != characters.end() && !name->second.empty() ? name->second
                                                                 : std::format("character {}", n + 1);
    }

    [[nodiscard]] const data::House* houseOf(std::int64_t number) const {
        return maps && number > 0 ? maps->houses().find(static_cast<std::uint32_t>(number)) : nullptr;
    }

    // Its name; one the table names only as a house: its kind and whose.
    static std::string houseName(const data::House& house) {
        if (!house.name.empty() && house.name != "House") {
            return house.name;
        }
        std::string said = house.type.empty() ? house.name : house.type;
        if (!house.owner.empty()) {
            said += " of " + house.owner;
        }
        return said;
    }
};

} // namespace

core::Result<ActionTexts> parseActionTexts(std::string_view json, std::string_view source) {
    const auto parsed = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (!parsed.is_object()) {
        return core::makeError("not a JSON object of texts", std::string(source));
    }
    ActionTexts texts;
    for (const auto& [name, text] : parsed.items()) {
        if (!text.is_string()) {
            return core::makeError(std::format("{}: not a text", name), std::string(source));
        }
        texts.emplace(name, text.get<std::string>());
    }
    return texts;
}

std::vector<std::string> namedParams(std::string_view text) {
    std::vector<std::string> names;
    for (auto open = text.find('{'); open != std::string_view::npos; open = text.find('{', open + 1)) {
        const auto close = text.find('}', open);
        if (close == std::string_view::npos) {
            break;
        }
        names.emplace_back(text.substr(open + 1, close - open - 1));
    }
    return names;
}

std::string fillText(std::string_view text, const game::ActionParams& params, const ValueNamer& namer) {
    // A part in brackets is left out when a parameter it names is missing.
    if (const auto open = text.find('['); open != std::string_view::npos) {
        const auto close = text.find(']', open);
        if (close != std::string_view::npos) {
            const auto part = text.substr(open + 1, close - open - 1);
            // ... or names nothing (an item 0).
            const bool whole = std::ranges::all_of(namedParams(part), [&](const std::string& name) {
                const auto found = std::ranges::find(params, name, &game::ActionParams::value_type::first);
                return found != params.end() && !namer(name, found->second).empty();
            });
            return fillText(text.substr(0, open), params, namer) +
                   (whole ? fillText(part, params, namer) : std::string()) +
                   fillText(text.substr(close + 1), params, namer);
        }
    }
    std::string out;
    std::size_t at = 0;
    while (at < text.size()) {
        const auto open = text.find('{', at);
        const auto close = open == std::string_view::npos ? open : text.find('}', open);
        if (close == std::string_view::npos) {
            out += text.substr(at);
            break;
        }
        out += text.substr(at, open - at);
        const auto name = text.substr(open + 1, close - open - 1);
        const auto param = std::ranges::find(params, name, &game::ActionParams::value_type::first);
        out += param != params.end() ? namer(name, param->second) : std::string("?");
        at = close + 1;
    }
    return out;
}

std::string gameTime(std::uint64_t ticks) {
    const auto minutes = ticks / game::GameClock::kTicksPerMinute;
    const auto day = minutes / game::GameClock::kMinutesPerDay;
    const auto ofDay = minutes % game::GameClock::kMinutesPerDay;
    return std::format("day {} {:02}:{:02}", day + 1, ofDay / 60, ofDay % 60);
}

int runLog(std::span<const std::string_view> args, std::ostream& out, std::ostream& err) {
    std::optional<std::string_view> data;
    std::string textsFile = MM6R_LOG_TEXTS;
    std::optional<std::optional<std::int64_t>> state;
    std::optional<std::string_view> saveFile;
    for (const auto arg : args) {
        if (arg.starts_with("--data=")) {
            data = arg.substr(7);
        } else if (arg.starts_with("--texts=")) {
            textsFile = std::string(arg.substr(8));
        } else if (arg == "--state") {
            state = std::optional<std::int64_t>{};
        } else if (arg.starts_with("--state=")) {
            std::int64_t ticks = 0;
            const auto digits = arg.substr(8);
            if (std::from_chars(digits.data(), digits.data() + digits.size(), ticks).ec != std::errc{}) {
                err << "mm6log: bad --state: " << arg << '\n';
                return kLogUsage;
            }
            state = ticks;
        } else if (!arg.starts_with("--") && !saveFile) {
            saveFile = arg;
        } else {
            err << "usage: mm6log [--data=<game dir>] [--texts=<actions.json>] [--state[=<ticks>]] "
                   "<save.mm6>\n";
            return kLogUsage;
        }
    }
    if (!saveFile) {
        err << "usage: mm6log [--data=<game dir>] [--texts=<actions.json>] [--state[=<ticks>]] <save.mm6>\n";
        return kLogUsage;
    }
    const auto archive = data::LodArchive::open(std::filesystem::path(*saveFile));
    if (!archive) {
        err << "mm6log: " << archive.error().context << ": " << archive.error().message << '\n';
        return kLogFailure;
    }
    const auto bytes = archive.value().data(kLogFile);
    if (!bytes) {
        err << "mm6log: " << *saveFile << ": no log of the actions in it\n";
        return kLogFailure;
    }
    std::string text(bytes.value().size(), '\0');
    std::ranges::transform(bytes.value(), text.begin(), [](std::byte b) { return std::to_integer<char>(b); });
    const auto entries = game::readActionLog(text);

    if (state) {
        const auto ticks =
            state->value_or(entries.empty() ? 0 : static_cast<std::int64_t>(entries.back().ticks));
        for (const auto& [name, value] : game::stateOfLog(entries, ticks)) {
            out << name << " = " << value << '\n';
        }
        return kLogOk;
    }

    const auto textsJson = readFile(textsFile);
    if (!textsJson) {
        err << "mm6log: cannot read " << textsFile << '\n';
        return kLogFailure;
    }
    const auto texts = parseActionTexts(*textsJson, textsFile);
    if (!texts) {
        err << "mm6log: " << texts.error().context << ": " << texts.error().message << '\n';
        return kLogFailure;
    }
    Namer names;
    // The game: given, MM6R_DATA_PATH, or the one whose Saves the save is in.
    auto dir = dataDir(data);
    if (!dir) {
        const auto saves = std::filesystem::path(*saveFile).parent_path();
        if (std::error_code error; std::filesystem::exists(saves.parent_path() / "data", error)) {
            dir = saves.parent_path();
        }
    }
    if (dir) {
        if (auto maps = game::LodMapSource::open(*dir)) {
            names.maps.emplace(std::move(maps).value());
        } else {
            err << "mm6log: no names from " << dir->generic_string() << ": " << maps.error().message << '\n';
        }
        if (auto catalog = assets::AssetCatalog::open(*dir)) {
            names.catalog.emplace(std::move(catalog).value());
        }
    }
    if (auto rules = rules::loadRuleset(MM6R_RULES_DIR, "mm6")) {
        names.rules.emplace(std::move(rules).value());
    }
    for (const auto& entry : entries) {
        names.learn(entry);
        const ValueNamer namer = [&names, &entry](std::string_view param, const game::ActionValue& value) {
            return names.name(entry, param, value);
        };
        const auto& info = game::actionInfo(entry.action);
        const auto found = texts.value().find(info.name);
        auto line = found != texts.value().end() ? fillText(found->second, entry.params, namer)
                                                 : std::string(info.name);
        if (!line.empty()) {
            line.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(line.front())));
        }
        // What goes on by itself is told by what it changed.
        const bool byItself = entry.action >= game::Action::Expired && entry.action <= game::Action::Prison;
        const auto changed = byItself && !entry.changes.empty()
                                 ? " (" + names.changesText(entry.changes) + ")"
                                 : std::string();
        out << entry.host << "  " << gameTime(entry.ticks) << "  " << names.mapName(entry.map) << "  " << line
            << changed << '\n';
    }
    return kLogOk;
}

} // namespace mm6r::tools
