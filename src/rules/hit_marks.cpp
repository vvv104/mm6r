#include "mm6r/rules/hit_marks.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <format>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

float HitMarkRules::sizeOf(int damage) const {
    for (std::size_t i = sizes.size(); i-- > 0;) {
        const auto& size = sizes[i];
        if (damage < size.damage) {
            continue;
        }
        if (i + 1 == sizes.size()) {
            return size.from;
        }
        const float part =
            static_cast<float>(damage - size.damage) / static_cast<float>(sizes[i + 1].damage - size.damage);
        return size.from + (part * (size.to - size.from));
    }
    return 0.0f;
}

float HitMarkRules::heightOn(std::uint32_t kind, float height) const {
    float at = rise * height;
    for (const auto& one : lower) {
        if (kind >= one.first && kind <= one.last) {
            at -= one.by;
        }
    }
    return at;
}

Result<HitMarkRules> parseHitMarks(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    HitMarkRules out;
    const auto entry = root.find("hitMarks");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: hitMarks", source);
    try {
        out.group = entry->at("group").get<std::string>();
        out.rise = entry->at("rise").get<float>();
        for (const auto& size : entry->at("sizes")) {
            out.sizes.push_back({.damage = size.at(0).get<int>(),
                                 .from = size.at(1).get<float>(),
                                 .to = size.at(2).get<float>()});
        }
        for (const auto& one : entry->at("lower")) {
            out.lower.push_back({.first = one.at(0).get<std::uint32_t>(),
                                 .last = one.at(1).get<std::uint32_t>(),
                                 .by = one.at(2).get<float>()});
        }
        if (entry->contains("elements")) {
            for (const auto& [element, group] : entry->at("elements").items()) {
                out.elements.emplace(element, group.get<std::string>());
            }
            out.elementSize = entry->at("elementSize").get<float>();
        }
    } catch (const nlohmann::json::exception&) {
        return makeError(
            "a group, a rise, sizes [damage, from, to] and lower [first, last, by] are required, "
            "and an elementSize with elements",
            where);
    }
    for (std::size_t i = 0; i < out.sizes.size(); ++i) {
        if (out.sizes[i].damage < 1 || (i > 0 && out.sizes[i].damage <= out.sizes[i - 1].damage)) {
            return makeError("the sizes' damage rises from 1", where);
        }
    }
    return out;
}

} // namespace mm6r::rules
