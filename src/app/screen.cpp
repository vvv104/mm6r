#include "mm6r/app/screen.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <string>
#include <utility>

namespace mm6r::app {

GameRect fitAspect(IVec2 window) {
    if (window.x <= 0 || window.y <= 0) {
        return {};
    }
    const float aspect = static_cast<float>(window.x) / static_cast<float>(window.y);
    IVec2 size = window;
    if (aspect > kMaxAspect) {
        size.x = static_cast<int>(std::lround(static_cast<float>(window.y) * kMaxAspect));
    } else if (aspect < kMinAspect) {
        size.y = static_cast<int>(std::lround(static_cast<float>(window.x) / kMinAspect));
    }
    return {.origin = (window - size) / 2, .size = size};
}

core::Result<DisplaySettings> parseDisplaySettings(std::string_view json, std::string_view source,
                                                   const DisplaySettings& base) {
    const auto parsed = nlohmann::json::parse(json, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return core::makeError("a JSON object is required", std::string(source));
    }
    DisplaySettings settings = base;
    for (const auto& [key, flag] :
         {std::pair{"fullscreen", &settings.fullscreen}, std::pair{"maximized", &settings.maximized},
          std::pair{"fps", &settings.fps}}) {
        if (const auto it = parsed.find(key); it != parsed.end()) {
            if (!it->is_boolean()) {
                return core::makeError("true or false is required", std::string(source) + ": " + key);
            }
            *flag = it->get<bool>();
        }
    }
    if (const auto it = parsed.find("window"); it != parsed.end()) {
        const bool valid = it->is_array() && it->size() == 2 && (*it)[0].is_number_integer() &&
                           (*it)[1].is_number_integer() && (*it)[0].get<int>() > 0 && (*it)[1].get<int>() > 0;
        if (!valid) {
            return core::makeError("two whole numbers from 1 are required", std::string(source) + ": window");
        }
        settings.window = IVec2((*it)[0].get<int>(), (*it)[1].get<int>());
    }
    return settings;
}

std::string displaySettingsJson(const DisplaySettings& settings) {
    const nlohmann::json out{{"fullscreen", settings.fullscreen},
                             {"maximized", settings.maximized},
                             {"window", {settings.window.x, settings.window.y}},
                             {"fps", settings.fps}};
    constexpr int kIndent = 2;
    return out.dump(kIndent) + "\n";
}

} // namespace mm6r::app
