#include "mm6r/rules/sky.h"

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <cmath>
#include <format>
#include <numbers>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kHoursPerDay = 24.0;

double radians(double degrees) {
    return degrees * kPi / 180.0;
}

// The hour angle of the sun (0 at noon, growing westwards): the day from
// sunrise to sunset is the half circle from -pi/2 to pi/2, the night the
// other half.
double hourAngle(const SkyRules& rules, double hour) {
    const double day = rules.sunset - rules.sunrise;
    const double night = kHoursPerDay - day;
    const double sinceRise =
        std::fmod(std::fmod(hour - rules.sunrise, kHoursPerDay) + kHoursPerDay, kHoursPerDay);
    if (sinceRise <= day) {
        return (-kPi / 2.0) + (kPi * sinceRise / day);
    }
    return (kPi / 2.0) + (kPi * (sinceRise - day) / night);
}

// A body of declination `declination` at hour angle `angle`, seen from the
// latitude of the rules (radians).
Vec3 seen(const SkyRules& rules, double declination, double angle) {
    const double latitude = radians(rules.latitude);
    const double east = -std::cos(declination) * std::sin(angle);
    const double north = (std::sin(declination) * std::cos(latitude)) -
                         (std::cos(declination) * std::cos(angle) * std::sin(latitude));
    const double up = (std::sin(declination) * std::sin(latitude)) +
                      (std::cos(declination) * std::cos(angle) * std::cos(latitude));
    return glm::normalize(Vec3(static_cast<float>(east), static_cast<float>(north), static_cast<float>(up)));
}

} // namespace

Vec3 sunDirection(const SkyRules& rules, double hour) noexcept {
    return seen(rules, 0.0, hourAngle(rules, hour));
}

double moonPhase(const SkyRules& rules, double days) noexcept {
    const double phase = (days - rules.newAt) / rules.month;
    return phase - std::floor(phase);
}

double moonLight(double phase) noexcept {
    return (1.0 - std::cos(2.0 * kPi * phase)) / 2.0;
}

Vec3 moonDirection(const SkyRules& rules, double days) noexcept {
    const double hour = (days - std::floor(days)) * kHoursPerDay;
    const double angle = hourAngle(rules, hour) - (2.0 * kPi * moonPhase(rules, days));
    const double declination = radians(rules.swing) * std::sin(2.0 * kPi * days / rules.swingDays);
    return seen(rules, declination, angle);
}

Vec3 toStars(const SkyRules& rules, double hour, Vec3 seen) noexcept {
    // First into the frame of the pole and the meridian (the inverse of
    // `seen` above): x at the meridian's highest point, y west, z the pole.
    const double latitude = radians(rules.latitude);
    const double x = (seen.z * std::cos(latitude)) - (seen.y * std::sin(latitude));
    const double y = -static_cast<double>(seen.x);
    const double z = (seen.z * std::sin(latitude)) + (seen.y * std::cos(latitude));
    // Then turned back by the sky's turn at the hour.
    const double turn = hourAngle(rules, hour);
    return {static_cast<float>((x * std::cos(turn)) + (y * std::sin(turn))),
            static_cast<float>((y * std::cos(turn)) - (x * std::sin(turn))), static_cast<float>(z)};
}

Result<SkyRules> parseSkyRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto where = std::format("{}: sky", source);
    const auto entry = root.find("sky");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", where);
    }
    SkyRules out;
    try {
        out.latitude = entry->at("latitude").get<double>();
        out.sunrise = entry->at("sunrise").get<double>();
        out.sunset = entry->at("sunset").get<double>();
        const auto& moon = entry->at("moon");
        out.month = moon.at("month").get<double>();
        out.newAt = moon.at("newAt").get<double>();
        out.swing = moon.at("swing").get<double>();
        out.swingDays = moon.at("swingDays").get<double>();
    } catch (const nlohmann::json::exception& error) {
        return makeError(error.what(), where);
    }
    if (out.sunrise < 0.0 || out.sunset <= out.sunrise || out.sunset >= kHoursPerDay || out.month <= 0.0 ||
        out.swingDays <= 0.0 || std::abs(out.latitude) >= 90.0) {
        return makeError("a sunrise before the sunset within the day, a month and a swing of days above 0, "
                         "a latitude within 90",
                         where);
    }
    return out;
}

} // namespace mm6r::rules
