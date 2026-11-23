#include "mm6r/rules/journeys.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <numbers>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), lowerAscii);
    return out;
}

constexpr int kWeekdays = 7;

} // namespace

bool Journey::runsOn(int weekday) const noexcept {
    return weekday >= 0 && weekday < kWeekdays && (weekdays & (1U << static_cast<unsigned>(weekday))) != 0;
}

std::vector<const Journey*> Journeys::from(std::uint32_t house) const {
    std::vector<const Journey*> found;
    for (const auto& journey : list) {
        if (journey.house == house) {
            found.push_back(&journey);
        }
    }
    return found;
}

Result<Journeys> parseJourneys(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    Journeys result;
    const auto journeys = root.find("journeys");
    if (journeys == root.end()) {
        return result;
    }
    if (!journeys->is_array()) {
        return makeError("an array is required", std::format("{}: journeys", source));
    }
    for (std::size_t i = 0; i < journeys->size(); ++i) {
        const auto& entry = (*journeys)[i];
        const auto where = [&](std::string_view key) {
            return std::format("{}: journeys[{}].{}", source, i, key);
        };
        if (!entry.is_object()) {
            return makeError("an object is required", std::format("{}: journeys[{}]", source, i));
        }
        Journey journey;
        const auto house = entry.find("house");
        if (house == entry.end() || !house->is_number_unsigned() || house->get<std::uint32_t>() == 0) {
            return makeError("a positive whole number is required", where("house"));
        }
        journey.house = house->get<std::uint32_t>();
        const auto map = entry.find("map");
        if (map == entry.end() || !map->is_string()) {
            return makeError("a map file name is required", where("map"));
        }
        journey.map = lowered(map->get<std::string>());
        if (!journey.map.ends_with(".odm") && !journey.map.ends_with(".blv")) {
            return makeError("a map file name is required (*.odm or *.blv)", where("map"));
        }
        const auto weekdays = entry.find("weekdays");
        if (weekdays == entry.end() || !weekdays->is_array()) {
            return makeError("an array of weekdays is required", where("weekdays"));
        }
        for (const auto& day : *weekdays) {
            if (!day.is_number_unsigned() || day.get<unsigned>() >= kWeekdays) {
                return makeError("weekdays are 0 (Sunday) to 6", where("weekdays"));
            }
            journey.weekdays = static_cast<std::uint8_t>(journey.weekdays | (1U << day.get<unsigned>()));
        }
        const auto days = entry.find("days");
        if (days == entry.end() || !days->is_number_unsigned() || days->get<int>() <= 0) {
            return makeError("a positive whole number is required", where("days"));
        }
        journey.days = days->get<int>();
        const auto position = entry.find("position");
        if (position == entry.end() || !position->is_array() || position->size() != 3 ||
            !std::ranges::all_of(*position, [](const auto& v) { return v.is_number(); })) {
            return makeError("three numbers are required", where("position"));
        }
        journey.position = {(*position)[0].get<float>(), (*position)[1].get<float>(),
                            (*position)[2].get<float>()};
        const auto yaw = entry.find("yawDegrees");
        if (yaw == entry.end() || !yaw->is_number()) {
            return makeError("a number is required", where("yawDegrees"));
        }
        journey.yaw = yaw->get<float>() * std::numbers::pi_v<float> / 180.0f;
        const auto bit = entry.find("questBit");
        if (bit == entry.end() || !bit->is_number_unsigned()) {
            return makeError("a whole number is required (0 for none)", where("questBit"));
        }
        journey.questBit = bit->get<std::int32_t>();
        result.list.push_back(std::move(journey));
    }
    return result;
}

Result<Journeys> loadJourneys(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseJourneys(text.value(), file.generic_string());
}

} // namespace mm6r::rules
