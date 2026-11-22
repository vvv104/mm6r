#include "mm6r/rules/clock.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<Clock> parseClock(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto clock = root.find("clock");
    if (clock == root.end() || !clock->is_object()) {
        return makeError("no clock object", std::format("{}: clock", source));
    }
    const auto pace = clock->find("gameSecondsPerRealSecond");
    if (pace == clock->end() || !pace->is_number() || pace->get<double>() <= 0.0) {
        return makeError("a positive number is required",
                         std::format("{}: clock.gameSecondsPerRealSecond", source));
    }
    return Clock{.gameSecondsPerRealSecond = pace->get<float>()};
}

Result<Clock> loadClock(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseClock(text.value(), file.generic_string());
}

} // namespace mm6r::rules
