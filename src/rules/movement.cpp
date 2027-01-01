#include "mm6r/rules/movement.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <string>
#include <utility>

#include "rules_file.h"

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
    float steepestClimbDegrees = 0.0f;
    const std::array<std::pair<const char*, float*>, 17> fields{{
        {"speed", &result.speed},
        {"runFactor", &result.runFactor},
        {"backFactor", &result.backFactor},
        {"strafeFactor", &result.strafeFactor},
        {"turnRateDegrees", &turnRateDegrees},
        {"eyeHeight", &result.eyeHeight},
        {"gravity", &result.gravity},
        {"jumpSpeed", &result.jumpSpeed},
        {"radius", &result.radius},
        {"height", &result.height},
        {"stepHeight", &result.stepHeight},
        {"ceilingGive", &result.ceilingGive},
        {"steepRise", &result.steepRise},
        {"reach", &result.reach},
        {"fallHeight", &result.fallHeight},
        {"fallDamagePercent", &result.fallDamagePercent},
        {"steepestClimbDegrees", &steepestClimbDegrees},
    }};
    for (const auto& [key, target] : fields) {
        const auto field = movement->find(key);
        if (field == movement->end() || !field->is_number() || field->get<double>() <= 0.0) {
            return makeError("a positive number is required", std::format("{}: movement.{}", source, key));
        }
        *target = field->get<float>();
    }
    const std::array<std::pair<const char*, bool*>, 2> switches{{
        {"runsAllWays", &result.runsAllWays},
        {"followsSlopesDown", &result.followsSlopesDown},
    }};
    for (const auto& [key, target] : switches) {
        const auto field = movement->find(key);
        if (field == movement->end() || !field->is_boolean()) {
            return makeError("true or false is required", std::format("{}: movement.{}", source, key));
        }
        *target = field->get<bool>();
    }
    {
        const auto frames = movement->find("indoorFallFrames");
        const auto anew = movement->find("indoorFallAnew");
        if ((frames == movement->end()) != (anew == movement->end())) {
            return makeError("indoorFallFrames and indoorFallAnew go together",
                             std::format("{}: movement", source));
        }
        if (frames != movement->end()) {
            if (!frames->is_number() || frames->get<double>() <= 0.0 || !anew->is_number() ||
                anew->get<double>() <= 0.0) {
                return makeError("positive numbers are required",
                                 std::format("{}: movement.indoorFallFrames, indoorFallAnew", source));
            }
            result.indoorFallFrames = frames->get<float>();
            result.indoorFallAnew = anew->get<float>();
        }
    }
    if (const auto lift = movement->find("indoorLift"); lift != movement->end()) {
        if (!lift->is_number() || lift->get<double>() < 0.0) {
            return makeError("a number of 0 or more is required",
                             std::format("{}: movement.indoorLift", source));
        }
        result.indoorLift = lift->get<float>();
    }
    result.turnRate = turnRateDegrees * std::numbers::pi_v<float> / 180.0f;
    if (const auto units = movement->find("angleUnits"); units != movement->end()) {
        const auto step = movement->find("lookStep");
        const auto most = movement->find("lookMost");
        if (!units->is_number() || units->get<double>() <= 0.0 || step == movement->end() ||
            !step->is_number() || most == movement->end() || !most->is_number()) {
            return makeError("angleUnits above 0 with lookStep and lookMost are required",
                             std::format("{}: movement", source));
        }
        const float radian = 2.0f * std::numbers::pi_v<float> / units->get<float>();
        result.lookStep = step->get<float>() * radian;
        result.lookMost = most->get<float>() * radian;
    }
    {
        const auto ceiling = movement->find("flyCeiling");
        const auto run = movement->find("flyRunFactor");
        if ((ceiling == movement->end()) != (run == movement->end())) {
            return makeError("flyCeiling and flyRunFactor go together", std::format("{}: movement", source));
        }
        if (run != movement->end()) {
            if (!ceiling->is_number() || !run->is_number() || run->get<double>() <= 0.0) {
                return makeError("a flyCeiling and a positive flyRunFactor are required",
                                 std::format("{}: movement", source));
            }
            result.flyCeiling = ceiling->get<float>();
            result.flyRunFactor = run->get<float>();
        }
    }
    if (const auto sway = movement->find("flySway"); sway != movement->end()) {
        if (!sway->is_object() || !sway->contains("height") || !sway->contains("milliseconds") ||
            !sway->at("height").is_number() || !sway->at("milliseconds").is_number() ||
            sway->at("milliseconds").get<double>() <= 0.0) {
            return makeError("flySway: a height and positive milliseconds are required",
                             std::format("{}: movement", source));
        }
        result.flySwayHeight = sway->at("height").get<float>();
        result.flySwayMilliseconds = sway->at("milliseconds").get<float>();
    }
    if (const auto most = movement->find("freeLookMostDegrees"); most != movement->end()) {
        if (!most->is_number() || most->get<double>() <= 0.0 || most->get<double>() >= 90.0) {
            return makeError("between 0 and 90 degrees is required",
                             std::format("{}: movement.freeLookMostDegrees", source));
        }
        result.freeLookMost = most->get<float>() * std::numbers::pi_v<float> / 180.0f;
    }
    if (steepestClimbDegrees >= 90.0f) {
        return makeError("below 90 degrees is required",
                         std::format("{}: movement.steepestClimbDegrees", source));
    }
    result.steepestClimb = steepestClimbDegrees * std::numbers::pi_v<float> / 180.0f;
    return result;
}

Result<Movement> loadMovement(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseMovement(text.value(), file.generic_string());
}

float flySway(const Movement& movement, double milliseconds) noexcept {
    if (movement.flySwayMilliseconds <= 0.0f) {
        return 0.0f;
    }
    const double turn = std::fmod(milliseconds, static_cast<double>(movement.flySwayMilliseconds)) /
                        static_cast<double>(movement.flySwayMilliseconds);
    return movement.flySwayHeight * static_cast<float>(std::cos(2.0 * std::numbers::pi * turn));
}

float fallHeightIndoors(const Movement& movement) noexcept {
    if (movement.indoorFallFrames <= 0.0f || movement.gravity <= 0.0f) {
        return movement.fallHeight;
    }
    const float speed = movement.indoorFallAnew * movement.indoorFallFrames;
    return std::max(movement.fallHeight, speed * speed / (2.0f * movement.gravity));
}

} // namespace mm6r::rules
