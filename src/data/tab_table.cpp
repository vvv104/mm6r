#include "mm6r/data/tab_table.h"

#include <charconv>
#include <format>
#include <utility>

namespace mm6r::data {

core::Result<TabTable> TabTable::parse(std::string_view text, std::string source) {
    TabTable table;
    std::vector<std::string> row;
    std::string field;
    std::size_t pos = 0;
    std::size_t line = 1;

    const auto endField = [&] { row.push_back(std::exchange(field, {})); };
    const auto endRow = [&] {
        endField();
        table.m_rows.push_back(std::exchange(row, {}));
    };

    while (pos < text.size()) {
        if (field.empty() && text[pos] == '"') {
            // Quoted field: up to the closing quote; "" is a literal quote.
            const std::size_t startLine = line;
            ++pos;
            bool closed = false;
            while (pos < text.size()) {
                const char c = text[pos++];
                if (c == '"') {
                    if (pos < text.size() && text[pos] == '"') {
                        field.push_back('"');
                        ++pos;
                        continue;
                    }
                    closed = true;
                    break;
                }
                if (c == '\n') {
                    ++line;
                }
                field.push_back(c);
            }
            if (!closed) {
                return core::makeError("unterminated quoted field",
                                       std::format("{} line {}", source, startLine));
            }
            continue; // text after the closing quote is appended below
        }

        const char c = text[pos++];
        if (c == '\t') {
            endField();
        } else if (c == '\n') {
            if (!field.empty() && field.back() == '\r') {
                field.pop_back();
            }
            endRow();
            ++line;
        } else {
            field.push_back(c);
        }
    }
    if (!field.empty() || !row.empty()) {
        endRow();
    }
    return table;
}

std::string_view TabTable::cell(std::size_t row, std::size_t column) const {
    if (row >= m_rows.size() || column >= m_rows[row].size()) {
        return {};
    }
    return m_rows[row][column];
}

std::optional<double> cellReal(std::string_view cell) {
    while (!cell.empty() && cell.front() == ' ') {
        cell.remove_prefix(1);
    }
    while (!cell.empty() && cell.back() == ' ') {
        cell.remove_suffix(1);
    }
    double value = 0.0;
    const auto [end, error] = std::from_chars(cell.data(), cell.data() + cell.size(), value);
    if (cell.empty() || error != std::errc{} || end != cell.data() + cell.size()) {
        return std::nullopt;
    }
    return value;
}

std::optional<int> cellNumber(std::string_view cell) {
    while (!cell.empty() && cell.front() == ' ') {
        cell.remove_prefix(1);
    }
    while (!cell.empty() && cell.back() == ' ') {
        cell.remove_suffix(1);
    }
    int value = 0;
    const auto [end, error] = std::from_chars(cell.data(), cell.data() + cell.size(), value);
    if (cell.empty() || error != std::errc{} || end != cell.data() + cell.size()) {
        return std::nullopt;
    }
    return value;
}

} // namespace mm6r::data
