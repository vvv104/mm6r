#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The notes each tab of the book of notes lists (06): facts of the exe
// (ADR-0013), `notes.tabs` of a rules file such as rules/mm6.json. By tab in
// the order of its buttons (Potion, Fountain, Obelisk, Seer, Miscellaneous
// Notes), the numbers of Autonote.txt in the order the tab shows them.
struct NoteTabs {
    std::vector<std::vector<std::int32_t>> tabs;
};

[[nodiscard]] core::Result<NoteTabs> parseNoteTabs(std::string_view json, std::string_view source);

// The notes of `tab` among those `taken`, in the order the tab lists them;
// none for a tab past the list.
[[nodiscard]] std::vector<std::int32_t> notesOfTab(const NoteTabs& rules, std::size_t tab,
                                                   const std::set<std::int32_t>& taken);

} // namespace mm6r::rules
