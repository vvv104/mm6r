#include "mm6r/rules/notes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<NoteTabs> parseNoteTabs(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto where = std::format("{}: notes.tabs", source);
    const auto notes = root.find("notes");
    const nlohmann::json* tabs = nullptr;
    if (notes != root.end() && notes->is_object()) {
        if (const auto found = notes->find("tabs"); found != notes->end() && found->is_array()) {
            tabs = &*found;
        }
    }
    if (tabs == nullptr) {
        return makeError("an array of tabs is required", where);
    }
    NoteTabs out;
    out.tabs.reserve(tabs->size());
    for (const auto& tab : *tabs) {
        if (!tab.is_array() ||
            !std::ranges::all_of(tab, [](const nlohmann::json& n) { return n.is_number_integer(); })) {
            return makeError("each tab is an array of note numbers", where);
        }
        out.tabs.push_back(tab.get<std::vector<std::int32_t>>());
    }
    return out;
}

std::vector<std::int32_t> notesOfTab(const NoteTabs& rules, std::size_t tab,
                                     const std::set<std::int32_t>& taken) {
    std::vector<std::int32_t> out;
    if (tab >= rules.tabs.size()) {
        return out;
    }
    for (const auto note : rules.tabs[tab]) {
        if (taken.contains(note)) {
            out.push_back(note);
        }
    }
    return out;
}

} // namespace mm6r::rules
