#include "mm6r/rules/decorations.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

const DecorationContents::Kind* DecorationContents::kindOf(std::uint16_t decoration) const {
    for (const auto& kind : kinds) {
        if (std::ranges::find(kind.decorations, decoration) != kind.decorations.end()) {
            return &kind;
        }
    }
    return nullptr;
}

Result<DecorationContents> parseDecorationContents(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    DecorationContents out;
    const auto entry = root.find("decorationContents");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: decorationContents", source);
    if (!entry->is_object()) {
        return makeError("an object is required", where);
    }
    const auto firstEvent = entry->find("firstEvent");
    const auto firstVariable = entry->find("firstVariable");
    const auto slots = entry->find("slots");
    const auto kinds = entry->find("kinds");
    if (firstEvent == entry->end() || !firstEvent->is_number_unsigned() || firstVariable == entry->end() ||
        !firstVariable->is_number_unsigned() || slots == entry->end() || !slots->is_number_unsigned() ||
        kinds == entry->end() || !kinds->is_array()) {
        return makeError("firstEvent, firstVariable, slots and kinds are required", where);
    }
    out.firstEvent = firstEvent->get<int>();
    out.firstVariable = firstVariable->get<std::size_t>();
    out.slots = slots->get<std::size_t>();
    for (const auto& kind : *kinds) {
        const auto decorations = kind.find("decorations");
        const auto contents = kind.find("contents");
        if (!kind.is_object() || decorations == kind.end() || !decorations->is_array() ||
            contents == kind.end() || !contents->is_array() || contents->empty()) {
            return makeError("each kind needs decorations and contents", where);
        }
        DecorationContents::Kind read;
        for (const auto& decoration : *decorations) {
            if (!decoration.is_number_unsigned()) {
                return makeError("a decoration is a record of ddeclist.bin", where);
            }
            read.decorations.push_back(decoration.get<std::uint16_t>());
        }
        for (const auto& content : *contents) {
            const auto below = content.find("below");
            const auto value = content.find("value");
            const auto spread = content.find("spread");
            if (!content.is_object() || below == content.end() || !below->is_number_unsigned() ||
                value == content.end() || !value->is_number_unsigned() ||
                (spread != content.end() && !spread->is_number_unsigned())) {
                return makeError("a content needs below and value", where);
            }
            read.contents.push_back({.below = below->get<int>(),
                                     .value = value->get<int>(),
                                     .spread = spread != content.end() ? spread->get<int>() : 0});
        }
        out.kinds.push_back(std::move(read));
    }
    return out;
}

int startingContent(const DecorationContents::Kind& kind, int roll, int spreadRoll) {
    for (const auto& content : kind.contents) {
        if (roll < content.below) {
            return content.value + (content.spread > 0
                                        ? ((spreadRoll % content.spread) + content.spread) % content.spread
                                        : 0);
        }
    }
    return kind.contents.empty() ? 0 : kind.contents.back().value;
}

} // namespace mm6r::rules
