#pragma once

#include "mm6r/core/result.h"

#include <cassert>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// Tab-separated text table of the original game (Class.txt, MapStats.txt,
// ITEMS.TXT...). The files are Excel "Text (Tab delimited)" exports:
//
//   - records end with CRLF (a bare LF outside quotes also ends a record);
//   - fields are separated by tabs;
//   - a field that starts with a quote is quoted: it runs to the closing
//     quote, may contain tabs and line breaks (bare LF in the MM6 files),
//     and a doubled quote stands for one quote; text after the closing quote
//     up to the next separator is kept as is;
//   - a quote inside an unquoted field is literal.
//
// Header rows are not interpreted: every row, headers included, is returned
// as is. Text is kept in its original single-byte encoding (Windows-1252
// in the English version); converting it is up to the caller.
// Source: observed on the 30 tables of the MM6 icons.lod.
class TabTable {
public:
    // `source` names the table in errors. A trailing line break does not
    // produce an empty last row.
    static core::Result<TabTable> parse(std::string_view text, std::string source);

    [[nodiscard]] std::size_t rowCount() const noexcept { return m_rows.size(); }
    // Requires index < rowCount().
    [[nodiscard]] std::span<const std::string> row(std::size_t index) const {
        assert(index < m_rows.size());
        return m_rows[index];
    }

    // Cell text, or an empty string when the row has fewer cells.
    [[nodiscard]] std::string_view cell(std::size_t row, std::size_t column) const;

private:
    std::vector<std::vector<std::string>> m_rows;
};

// The whole number in a cell, spaces around it allowed; nullopt for an empty
// cell or one that holds anything else (the headers of the tables).
[[nodiscard]] std::optional<int> cellNumber(std::string_view cell);

// The number in a cell, whole or with a decimal point ("1.5"), spaces
// around it allowed; nullopt otherwise.
[[nodiscard]] std::optional<double> cellReal(std::string_view cell);

} // namespace mm6r::data
