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
    Clock result{.gameSecondsPerRealSecond = pace->get<float>()};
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
    return result;
}

Result<Clock> loadClock(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseClock(text.value(), file.generic_string());
}

} // namespace mm6r::rules
