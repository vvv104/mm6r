#include "mm6r/rules/movement.h"

#include <nlohmann/json.hpp>

#include <array>
#include <format>
#include <fstream>
#include <iterator>
#include <numbers>
#include <string>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<Movement> parseMovement(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto movement = root.find("movement");
    if (movement == root.end() || !movement->is_object()) {
        return makeError("no movement object", std::format("{}: movement", source));
    }
    Movement result;
    float turnRateDegrees = 0.0f;
    float maxSlopeDegrees = 0.0f;
    const std::array<std::pair<const char*, float*>, 10> fields{{
        {"speed", &result.speed},
        {"turnRateDegrees", &turnRateDegrees},
        {"eyeHeight", &result.eyeHeight},
        {"gravity", &result.gravity},
        {"jumpSpeed", &result.jumpSpeed},
        {"radius", &result.radius},
        {"height", &result.height},
        {"stepHeight", &result.stepHeight},
        {"maxSlopeDegrees", &maxSlopeDegrees},
        {"reach", &result.reach},
    }};
    for (const auto& [key, target] : fields) {
        const auto field = movement->find(key);
        if (field == movement->end() || !field->is_number() || field->get<double>() <= 0.0) {
            return makeError("a positive number is required", std::format("{}: movement.{}", source, key));
        }
        *target = field->get<float>();
    }
    result.turnRate = turnRateDegrees * std::numbers::pi_v<float> / 180.0f;
    result.maxSlope = maxSlopeDegrees * std::numbers::pi_v<float> / 180.0f;
    return result;
}

Result<Movement> loadMovement(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return makeError("cannot open", file.generic_string());
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return parseMovement(text, file.generic_string());
}

} // namespace mm6r::rules
