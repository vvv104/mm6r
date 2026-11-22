#pragma once

#include "mm6r/data/tab_table.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// A table of texts by number (icons.lod; 03-data-formats.md): column 0 the
// number, 1 the text. GLOBAL.TXT holds the game's own interface strings,
// npctopic.txt the topics of conversations, npctext.txt what people say.
// Rows whose first cell is not a number (the headers) are skipped.
class NumberedText {
public:
    static NumberedText parse(const TabTable& table);

    // The text numbered `number`; empty if there is none.
    [[nodiscard]] std::string_view at(std::size_t number) const;
    // How many numbers the table spans (the highest plus one).
    [[nodiscard]] std::size_t size() const noexcept { return m_strings.size(); }
    // Every text by number, gaps empty.
    [[nodiscard]] const std::vector<std::string>& strings() const noexcept { return m_strings; }

private:
    std::vector<std::string> m_strings; // by number, gaps empty
};

} // namespace mm6r::data
