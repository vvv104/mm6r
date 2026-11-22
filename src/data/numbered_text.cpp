#include "mm6r/data/numbered_text.h"

#include <charconv>
#include <optional>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kTextColumn = 1;

} // namespace

NumberedText NumberedText::parse(const TabTable& table) {
    NumberedText text;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto id = cellNumber(table.cell(r, kNumberColumn));
        if (!id || *id < 0) {
            continue;
        }
        const auto index = static_cast<std::size_t>(*id);
        if (index >= text.m_strings.size()) {
            text.m_strings.resize(index + 1);
        }
        text.m_strings[index] = std::string(table.cell(r, kTextColumn));
    }
    return text;
}

std::string_view NumberedText::at(std::size_t number) const {
    return number < m_strings.size() ? std::string_view(m_strings[number]) : std::string_view{};
}

} // namespace mm6r::data
