#include "mm6r/rules/entrances.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <format>
#include <string>
#include <system_error>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

std::string_view Entrances::pictureOf(std::uint8_t dialog) const noexcept {
    const auto found = pictures.find(dialog);
    return found != pictures.end() ? std::string_view(found->second) : std::string_view();
}

Result<Entrances> parseEntrances(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    Entrances result;
    const auto entrances = root.find("entrances");
    if (entrances == root.end()) {
        return result;
    }
    if (!entrances->is_object()) {
        return makeError("an object is required", std::format("{}: entrances", source));
    }
    if (const auto entered = entrances->find("enteredWithout"); entered != entrances->end()) {
        if (!entered->is_object()) {
            return makeError("an object is required", std::format("{}: entrances.enteredWithout", source));
        }
        for (const auto& [map, row] : entered->items()) {
            if (!row.is_number_unsigned()) {
                return makeError("a row of Trans.txt is required",
                                 std::format("{}: entrances.enteredWithout.{}", source, map));
            }
            result.enteredWithout.emplace(map, row.get<std::uint32_t>());
        }
    }
    const auto pictures = entrances->find("pictures");
    if (pictures == entrances->end()) {
        return result;
    }
    if (!pictures->is_object()) {
        return makeError("an object is required", std::format("{}: entrances.pictures", source));
    }
    for (const auto& [named, picture] : pictures->items()) {
        std::uint8_t dialog = 0;
        const auto* const end = named.data() + named.size();
        const auto [at, error] = std::from_chars(named.data(), end, dialog);
        if (error != std::errc() || at != end || dialog == 0) {
            return makeError("a dialog, 1 to 255, is required",
                             std::format("{}: entrances.pictures.{}", source, named));
        }
        if (!picture.is_string()) {
            return makeError("a name is required", std::format("{}: entrances.pictures.{}", source, named));
        }
        result.pictures.emplace(dialog, picture.get<std::string>());
    }
    return result;
}

Result<Entrances> loadEntrances(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseEntrances(text.value(), file.generic_string());
}

} // namespace mm6r::rules
