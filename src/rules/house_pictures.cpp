#include "mm6r/rules/house_pictures.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <format>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

const HousePicture* HousePictures::of(int picture) const {
    if (picture < 1 || static_cast<std::size_t>(picture) > pictures.size()) {
        return nullptr;
    }
    return &pictures[static_cast<std::size_t>(picture) - 1];
}

Result<HousePictures> parseHousePictures(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    HousePictures result;
    const auto list = root.find("housePictures");
    if (list == root.end()) {
        return result;
    }
    if (!list->is_array()) {
        return makeError("an array of pictures is required", std::format("{}: housePictures", source));
    }
    for (std::size_t i = 0; i < list->size(); ++i) {
        const auto& item = (*list)[i];
        const bool valid = item.is_object() && item.contains("video") && item["video"].is_string() &&
                           item.contains("panel") && item["panel"].is_number_integer() &&
                           item.contains("portrait") && item["portrait"].is_number_integer();
        if (!valid) {
            return makeError("a video name and panel and portrait numbers are required",
                             std::format("{}: housePictures[{}]", source, i));
        }
        result.pictures.push_back({.video = item["video"].get<std::string>(),
                                   .panel = item["panel"].get<int>(),
                                   .portrait = item["portrait"].get<int>()});
    }
    return result;
}

Result<HousePictures> loadHousePictures(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseHousePictures(text.value(), file.generic_string());
}

} // namespace mm6r::rules
