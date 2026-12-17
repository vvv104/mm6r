#include "mm6r/app/settings.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <charconv>
#include <format>
#include <map>
#include <string>
#include <system_error>

namespace mm6r::app {

namespace {

constexpr std::string_view kFullscreen = "Fullscreen";
constexpr std::string_view kMaximized = "Maximized";
constexpr std::string_view kWidth = "WindowWidth";
constexpr std::string_view kMusicVolume = "MusicVolume";
constexpr std::string_view kHeight = "WindowHeight";
// The command "fullscreen" has its own name here, beside the setting
// Fullscreen.
constexpr std::string_view kFullscreenKey = "FullscreenKey";

std::string lowered(std::string_view text) {
    std::string out(text);
    for (auto& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// A command's name in ControlKeys from its key here: "TurnLeft" "turnLeft".
std::string commandName(std::string_view key) {
    if (lowered(key) == lowered(kFullscreenKey)) {
        return "fullscreen";
    }
    std::string out(key);
    if (!out.empty()) {
        out.front() = static_cast<char>(std::tolower(static_cast<unsigned char>(out.front())));
    }
    return out;
}

// The keys of a value: "W, Up" ["W", "Up"]; nothing: null.
nlohmann::json keysOf(std::string_view value) {
    std::vector<std::string> names;
    while (!value.empty()) {
        const auto comma = value.find(',');
        auto name = value.substr(0, comma);
        while (!name.empty() && name.front() == ' ') {
            name.remove_prefix(1);
        }
        while (!name.empty() && name.back() == ' ') {
            name.remove_suffix(1);
        }
        if (!name.empty()) {
            names.emplace_back(name);
        }
        value.remove_prefix(comma == std::string_view::npos ? value.size() : comma + 1);
    }
    if (names.empty()) {
        return nullptr;
    }
    if (names.size() == 1) {
        return names.front();
    }
    return names;
}

std::optional<int> wholeNumber(std::string_view text) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

} // namespace

core::Result<Settings> readSettings(const IniFile& file, const IniFile& defaults, std::string_view source) {
    // The shipped values, then the player's, by the key whatever its case.
    std::map<std::string, std::pair<std::string, std::string>> values;
    for (const auto* ini : {&defaults, &file}) {
        for (auto& [key, value] : ini->entries(kSettingsSection)) {
            values[lowered(key)] = {key, value};
        }
    }
    Settings out;
    nlohmann::json commands = nlohmann::json::object();
    for (const auto& [lower, entry] : values) {
        const auto& [key, value] = entry;
        const auto where = std::format("{} [{}] {}", source, kSettingsSection, key);
        if (lower == lowered(kFullscreen) || lower == lowered(kMaximized)) {
            if (value != "0" && value != "1") {
                return core::makeError("0 or 1 is required", where);
            }
            (lower == lowered(kFullscreen) ? out.display.fullscreen : out.display.maximized) = value == "1";
        } else if (lower == lowered(kWidth) || lower == lowered(kHeight)) {
            const auto number = wholeNumber(value);
            if (!number || *number < 1) {
                return core::makeError("a whole number from 1 is required", where);
            }
            (lower == lowered(kWidth) ? out.display.window.x : out.display.window.y) = *number;
        } else if (lower == lowered(kMusicVolume)) {
            constexpr int kWhole = 100;
            const auto number = wholeNumber(value);
            if (!number || *number < 0 || *number > kWhole) {
                return core::makeError("a whole number from 0 to 100 is required", where);
            }
            out.musicVolume = *number;
        } else {
            commands[commandName(key)] = keysOf(value);
        }
    }
    auto keys = parseControlKeys(commands.dump(), std::format("{} [{}]", source, kSettingsSection));
    if (!keys) {
        return keys.error();
    }
    out.keys = std::move(keys).value();
    return out;
}

void putDisplay(IniFile& file, const DisplaySettings& display) {
    file.set(kSettingsSection, kFullscreen, display.fullscreen ? "1" : "0");
    file.set(kSettingsSection, kMaximized, display.maximized ? "1" : "0");
    file.set(kSettingsSection, kWidth, std::to_string(display.window.x));
    file.set(kSettingsSection, kHeight, std::to_string(display.window.y));
}

} // namespace mm6r::app
