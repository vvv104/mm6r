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
constexpr std::string_view kSoundVolume = "SoundVolume";
constexpr std::string_view kVoiceVolume = "VoiceVolume";
constexpr std::string_view kMouseSpeed = "MouseSpeed";
constexpr std::string_view kInvertMouse = "InvertMouse";
constexpr std::string_view kAlwaysRun = "AlwaysRun";
constexpr std::string_view kJumpFlies = "JumpFlies";
constexpr std::string_view kWalkSound = "WalkSound";
constexpr std::string_view kBilinearFiltering = "BilinearFiltering";
constexpr std::string_view kShowDamage = "ShowDamage";
constexpr std::string_view kShowOutline = "ShowOutline";
constexpr std::string_view kSkipIntro = "SkipIntro";
constexpr std::string_view kUseSystemCursor = "UseSystemCursor";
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
        bool* flag = nullptr;
        for (const auto& [name, target] :
             {std::pair{kFullscreen, &out.display.fullscreen}, std::pair{kMaximized, &out.display.maximized},
              std::pair{kInvertMouse, &out.invertMouse}, std::pair{kAlwaysRun, &out.alwaysRun},
              std::pair{kJumpFlies, &out.jumpFlies}, std::pair{kWalkSound, &out.walkSound},
              std::pair{kBilinearFiltering, &out.bilinearFiltering}, std::pair{kShowDamage, &out.showDamage},
              std::pair{kShowOutline, &out.showOutline}, std::pair{kSkipIntro, &out.skipIntro},
              std::pair{kUseSystemCursor, &out.useSystemCursor}}) {
            if (lower == lowered(name)) {
                flag = target;
            }
        }
        constexpr int kWhole = 100;
        int* percent = nullptr;
        for (const auto& [name, target] :
             {std::pair{kMusicVolume, &out.musicVolume}, std::pair{kSoundVolume, &out.soundVolume},
              std::pair{kVoiceVolume, &out.voiceVolume}}) {
            if (lower == lowered(name)) {
                percent = target;
            }
        }
        if (lower == "chinesefont") {
            const auto font = lowered(value);
            if (font.empty() || font == "n/a" || font == "auto") {
                out.chineseFont = "auto";
            } else {
                out.chineseFont = font == "original" ? font : value;
            }
        } else if (flag != nullptr) {
            if (value != "0" && value != "1") {
                return core::makeError("0 or 1 is required", where);
            }
            *flag = value == "1";
        } else if (lower == lowered(kWidth) || lower == lowered(kHeight)) {
            const auto number = wholeNumber(value);
            if (!number || *number < 1) {
                return core::makeError("a whole number from 1 is required", where);
            }
            (lower == lowered(kWidth) ? out.display.window.x : out.display.window.y) = *number;
        } else if (percent != nullptr) {
            const auto number = wholeNumber(value);
            if (!number || *number < 0 || *number > kWhole) {
                return core::makeError("a whole number from 0 to 100 is required", where);
            }
            *percent = *number;
        } else if (lower == lowered(kMouseSpeed)) {
            const auto number = wholeNumber(value);
            if (!number || *number < kLeastMouseSpeed || *number > kMostMouseSpeed) {
                return core::makeError("a whole number from 10 to 400 is required", where);
            }
            out.mouseSpeed = *number;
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

void putSettings(IniFile& file, const Settings& settings) {
    // Written only when chosen: an English copy's file never names it.
    if (settings.chineseFont != "auto") {
        file.set(kSettingsSection, "ChineseFont", settings.chineseFont);
    }
    putDisplay(file, settings.display);
    file.set(kSettingsSection, kMusicVolume, std::to_string(settings.musicVolume));
    file.set(kSettingsSection, kSoundVolume, std::to_string(settings.soundVolume));
    file.set(kSettingsSection, kVoiceVolume, std::to_string(settings.voiceVolume));
    file.set(kSettingsSection, kMouseSpeed, std::to_string(settings.mouseSpeed));
    for (const auto& [key, on] :
         {std::pair{kInvertMouse, settings.invertMouse}, std::pair{kAlwaysRun, settings.alwaysRun},
          std::pair{kJumpFlies, settings.jumpFlies}, std::pair{kWalkSound, settings.walkSound},
          std::pair{kBilinearFiltering, settings.bilinearFiltering},
          std::pair{kShowDamage, settings.showDamage}, std::pair{kShowOutline, settings.showOutline},
          std::pair{kSkipIntro, settings.skipIntro}, std::pair{kUseSystemCursor, settings.useSystemCursor}}) {
        file.set(kSettingsSection, key, on ? "1" : "0");
    }
    for (const auto& command : commands()) {
        // The key of a command: its name from a capital ("turnLeft"
        // "TurnLeft"), the full screen's its own.
        std::string key =
            command.name == "fullscreen" ? std::string(kFullscreenKey) : std::string(command.name);
        key.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(key.front())));
        file.set(kSettingsSection, key, bindingText(settings.keys.*(command.binding)));
    }
    // An earlier beta's Action, the left button's now.
    file.erase(kSettingsSection, "Action");
}

} // namespace mm6r::app
