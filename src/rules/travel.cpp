#include "mm6r/rules/travel.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<Travel> parseTravel(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto travel = root.find("travel");
    if (travel == root.end() || !travel->is_object()) {
        return makeError("no travel object", std::format("{}: travel", source));
    }
    Travel result;
    for (const auto& [key, target] : {std::pair{"edge", &result.edge}, std::pair{"wrap", &result.wrap}}) {
        const auto field = travel->find(key);
        if (field == travel->end() || !field->is_number() || field->get<double>() <= 0.0) {
            return makeError("a positive number is required", std::format("{}: travel.{}", source, key));
        }
        *target = field->get<float>();
    }
    if (result.wrap <= result.edge) {
        return makeError("the wrap must be more than the edge", std::format("{}: travel.wrap", source));
    }
    const auto days = travel->find("days");
    const auto dialog = travel->find("dialog");
    if (days == travel->end() || !days->is_number_unsigned() || days->get<int>() < 1) {
        return makeError("a whole number from 1 is required", std::format("{}: travel.days", source));
    }
    if (dialog == travel->end() || !dialog->is_number_unsigned() || dialog->get<unsigned>() > 255U) {
        return makeError("a dialog, 0 to 255, is required", std::format("{}: travel.dialog", source));
    }
    result.days = days->get<int>();
    result.dialog = dialog->get<std::uint8_t>();
    return result;
}

Result<Travel> loadTravel(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseTravel(text.value(), file.generic_string());
}

} // namespace mm6r::rules
