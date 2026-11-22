#include "mm6r/rules/arrivals.h"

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

} // namespace

const Arrival* Arrivals::find(std::uint32_t house, std::string_view map) const {
    const auto wanted = lowered(map);
    const auto found = std::ranges::find_if(
        list, [&](const Arrival& arrival) { return arrival.house == house && arrival.map == wanted; });
    return found == list.end() ? nullptr : &*found;
}

Result<Arrivals> parseArrivals(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    Arrivals result;
    const auto arrivals = root.find("arrivals");
    if (arrivals == root.end()) {
        return result;
    }
    if (!arrivals->is_array()) {
        return makeError("an array is required", std::format("{}: arrivals", source));
    }
    for (std::size_t i = 0; i < arrivals->size(); ++i) {
        const auto& entry = (*arrivals)[i];
        const auto where = [&](std::string_view key) {
            return std::format("{}: arrivals[{}].{}", source, i, key);
        };
        if (!entry.is_object()) {
            return makeError("an object is required", std::format("{}: arrivals[{}]", source, i));
        }
        Arrival arrival;
        const auto house = entry.find("house");
        if (house == entry.end() || !house->is_number_unsigned() || house->get<std::uint32_t>() == 0) {
            return makeError("a positive whole number is required", where("house"));
        }
        arrival.house = house->get<std::uint32_t>();
        const auto map = entry.find("map");
        if (map == entry.end() || !map->is_string()) {
            return makeError("a map file name is required", where("map"));
        }
        arrival.map = lowered(map->get<std::string>());
        if (!arrival.map.ends_with(".odm") && !arrival.map.ends_with(".blv")) {
            return makeError("a map file name is required (*.odm or *.blv)", where("map"));
        }
        const auto position = entry.find("position");
        if (position == entry.end() || !position->is_array() || position->size() != 3 ||
            !std::ranges::all_of(*position, [](const auto& v) { return v.is_number(); })) {
            return makeError("three numbers are required", where("position"));
        }
        arrival.position = {(*position)[0].get<float>(), (*position)[1].get<float>(),
                            (*position)[2].get<float>()};
        const auto yaw = entry.find("yawDegrees");
        if (yaw == entry.end() || !yaw->is_number()) {
            return makeError("a number is required", where("yawDegrees"));
        }
        arrival.yaw = yaw->get<float>() * std::numbers::pi_v<float> / 180.0f;
        result.list.push_back(std::move(arrival));
    }
    return result;
}

Result<Arrivals> loadArrivals(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseArrivals(text.value(), file.generic_string());
}

} // namespace mm6r::rules
