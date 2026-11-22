#include "mm6r/rules/house_videos.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <format>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

std::string_view HouseVideos::of(int picture) const {
    if (picture < 1 || static_cast<std::size_t>(picture) > names.size()) {
        return {};
    }
    return names[static_cast<std::size_t>(picture) - 1];
}

Result<HouseVideos> parseHouseVideos(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    HouseVideos result;
    const auto videos = root.find("houseVideos");
    if (videos == root.end()) {
        return result;
    }
    if (!videos->is_array()) {
        return makeError("an array of names is required", std::format("{}: houseVideos", source));
    }
    for (std::size_t i = 0; i < videos->size(); ++i) {
        if (!(*videos)[i].is_string()) {
            return makeError("a name is required", std::format("{}: houseVideos[{}]", source, i));
        }
        result.names.push_back((*videos)[i].get<std::string>());
    }
    return result;
}

Result<HouseVideos> loadHouseVideos(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseHouseVideos(text.value(), file.generic_string());
}

} // namespace mm6r::rules
