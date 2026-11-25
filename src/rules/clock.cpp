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
    Clock result;
    result.gameSecondsPerRealSecond = pace->get<float>();
    struct Field {
        const char* key;
        int* target;
        int least;
        int most;
    };
    for (const Field& field :
         {Field{.key = "daysPerMonth", .target = &result.daysPerMonth, .least = 1, .most = 1000},
          Field{.key = "monthsPerYear", .target = &result.monthsPerYear, .least = 1, .most = 1000},
          Field{.key = "firstYear", .target = &result.firstYear, .least = 0, .most = 1000000},
          Field{.key = "firstWeekday", .target = &result.firstWeekday, .least = 0, .most = 6}}) {
        const auto value = clock->find(field.key);
        if (value == clock->end() || !value->is_number_integer() || value->get<int>() < field.least ||
            value->get<int>() > field.most) {
            return makeError(std::format("a whole number from {} to {} is required", field.least, field.most),
                             std::format("{}: clock.{}", source, field.key));
        }
        *field.target = value->get<int>();
    }
    if (const auto moon = clock->find("moon"); moon != clock->end()) {
        const auto at = std::format("{}: clock.moon", source);
        if (!moon->is_array()) {
            return makeError("an array is required", at);
        }
        for (const auto& phase : *moon) {
            const int before = result.moon.empty() ? 0 : result.moon.back().from;
            if (!phase.is_object() || !phase.contains("from") || !phase["from"].is_number_integer() ||
                !phase.contains("text") || !phase["text"].is_number_integer() || !phase.contains("picture") ||
                !phase["picture"].is_string() || phase["from"].get<int>() <= before ||
                (result.moon.empty() && phase["from"].get<int>() != 1)) {
                return makeError("phases from day 1, each later, with from, text and picture are required",
                                 at);
            }
            result.moon.push_back({.from = phase["from"].get<int>(),
                                   .text = phase["text"].get<int>(),
                                   .picture = phase["picture"].get<std::string>()});
        }
    }
    if (const auto parts = clock->find("dayParts"); parts != clock->end()) {
        const auto at = std::format("{}: clock.dayParts", source);
        if (!parts->is_array()) {
            return makeError("an array is required", at);
        }
        constexpr int kHours = 24;
        for (const auto& part : *parts) {
            const int before = result.dayParts.empty() ? -1 : result.dayParts.back().from;
            if (!part.is_object() || !part.contains("from") || !part["from"].is_number_integer() ||
                !part.contains("text") || !part["text"].is_number_integer() ||
                part["from"].get<int>() <= before || part["from"].get<int>() >= kHours ||
                (result.dayParts.empty() && part["from"].get<int>() != 0)) {
                return makeError(
                    "parts from hour 0, each later and below 24, with from and text are required", at);
            }
            result.dayParts.push_back({.from = part["from"].get<int>(), .text = part["text"].get<int>()});
        }
    }
    return result;
}

const Clock::DayPart* dayPartAt(const Clock& clock, int hour) noexcept {
    const Clock::DayPart* found = nullptr;
    for (const auto& part : clock.dayParts) {
        if (part.from <= hour) {
            found = &part;
        }
    }
    return found;
}

const Clock::MoonPhase* moonOn(const Clock& clock, int day) noexcept {
    const Clock::MoonPhase* found = nullptr;
    for (const auto& phase : clock.moon) {
        if (phase.from <= day) {
            found = &phase;
        }
    }
    return found;
}

Result<Clock> loadClock(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseClock(text.value(), file.generic_string());
}

} // namespace mm6r::rules
