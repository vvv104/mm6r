#include "mm6r/tools/mm6log.h"

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/save_file.h"

#include <nlohmann/json.hpp>

#include <algorithm>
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

// The names the data gives the numbers of the log.
struct DataNames {
    std::optional<game::LodMapSource> maps;
    std::optional<assets::AssetCatalog> catalog;
};

std::string numberText(const game::ActionValue& value) {
    if (const auto* number = std::get_if<std::int64_t>(&value)) {
        return std::to_string(*number);
    }
    if (const auto* text = std::get_if<std::string>(&value)) {
        return *text;
    }
    std::string joined;
    for (const auto n : std::get<std::vector<std::int64_t>>(value)) {
        joined += joined.empty() ? "" : ", ";
        joined += std::to_string(n);
    }
    return "(" + joined + ")";
}

std::string nameOf(const DataNames& data, const std::map<std::int64_t, std::string>& characters,
                   std::string_view param, const game::ActionValue& value) {
    if (const auto* text = std::get_if<std::string>(&value)) {
        if ((param == "to" || param == "from") && data.catalog) {
            if (const auto name = data.catalog->mapStats().nameOf(*text)) {
                return std::string(*name);
            }
        }
        return *text;
    }
    const auto* number = std::get_if<std::int64_t>(&value);
    if (number == nullptr) {
        return numberText(value);
    }
    const auto n = *number;
    if (param == "character") {
        if (n < 0) {
            return "the party";
        }
        const auto name = characters.find(n);
        return name != characters.end() && !name->second.empty() ? name->second
                                                                 : std::format("character {}", n + 1);
    }
    if (n <= 0) {
        return param == "item" || param == "spell" ? std::string() : std::to_string(n);
    }
    const auto unsignedNumber = static_cast<std::uint32_t>(n);
    if (data.maps) {
        const auto& maps = *data.maps;
        if (param == "item") {
            if (const auto* item = maps.items().find(unsignedNumber)) {
                return item->name;
            }
        } else if (param == "house") {
            if (const auto* house = maps.houses().find(unsignedNumber)) {
                return house->name;
            }
        } else if (param == "spell") {
            if (const auto* spell = maps.spells().find(unsignedNumber)) {
                return spell->name;
            }
        } else if (param == "quest") {
            return std::string(maps.quests().at(unsignedNumber));
        } else if (param == "topic") {
            return std::string(maps.topics().at(unsignedNumber));
        } else if (param == "award") {
            return std::string(maps.awards().at(unsignedNumber));
        }
    }
    if (param == "kind" && data.catalog) {
        if (const auto* kind = data.catalog->monsterKinds().byNumber(static_cast<int>(n))) {
            return kind->name;
        }
    }
    return std::to_string(n);
}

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
    DataNames names;
    if (const auto dir = dataDir(data)) {
        if (auto maps = game::LodMapSource::open(*dir)) {
            names.maps.emplace(std::move(maps).value());
        } else {
            err << "mm6log: no names from " << dir->generic_string() << ": " << maps.error().message << '\n';
        }
        if (auto catalog = assets::AssetCatalog::open(*dir)) {
            names.catalog.emplace(std::move(catalog).value());
        }
    }
    std::map<std::int64_t, std::string> characters;
    const ValueNamer namer = [&](std::string_view param, const game::ActionValue& value) {
        return nameOf(names, characters, param, value);
    };
    for (const auto& entry : entries) {
        const auto& info = game::actionInfo(entry.action);
        // The names of the characters, as the entries that make them say.
        const auto param = [&entry](std::string_view name) {
            return std::ranges::find(entry.params, name, &game::ActionParams::value_type::first);
        };
        if (const auto who = param("character"), name = param("name");
            who != entry.params.end() && name != entry.params.end()) {
            if (const auto* n = std::get_if<std::int64_t>(&who->second)) {
                if (const auto* s = std::get_if<std::string>(&name->second)) {
                    characters[*n] = *s;
                }
            }
        }
        const auto found = texts.value().find(info.name);
        const auto line = found != texts.value().end() ? fillText(found->second, entry.params, namer)
                                                       : std::string(info.name);
        out << entry.host << "  " << gameTime(entry.ticks) << "  " << entry.map << "  " << line << '\n';
    }
    return kLogOk;
}

} // namespace mm6r::tools
