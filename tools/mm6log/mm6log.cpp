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
        const auto who = paramOf(entry, "character");
        const auto name = paramOf(entry, "name");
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
                if (const auto* item = maps->items().find(number)) {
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
            said.push_back(changeText(key, value));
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
        if (key.starts_with("item.")) {
            const auto item = numberAfter(key.substr(5));
            const auto* known = maps ? maps->items().find(static_cast<std::uint32_t>(item)) : nullptr;
            const auto name = known != nullptr ? known->name : std::format("item {}", item);
            return value != 0 ? std::format("{} x{}", name, value) : std::format("no {}", name);
        }
        if (key.starts_with('c') && key.size() > 2 && key[2] == '.') {
            return characterName(key[1] - '0') + " " + std::string(key.substr(3)) + " " +
                   std::to_string(value);
        }
        return std::string(key) + " " + std::to_string(value);
    }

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
        return core::Error{std::string(source), "not a JSON object of texts"};
    }
    ActionTexts texts;
    for (const auto& [name, text] : parsed.items()) {
        if (!text.is_string()) {
            return core::Error{std::string(source), std::format("{}: not a text", name)};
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
            const bool whole = std::ranges::all_of(namedParams(part), [&params](const std::string& name) {
                return std::ranges::find(params, name, &game::ActionParams::value_type::first) !=
                       params.end();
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
        const auto line = found != texts.value().end() ? fillText(found->second, entry.params, namer)
                                                       : std::string(info.name);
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
