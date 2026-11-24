#include "mm6r/data/tab_table.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <string_view>

using mm6r::data::TabTable;

namespace {

TabTable parseOk(std::string_view text) {
    auto table = TabTable::parse(text, "test.txt");
    REQUIRE(table.ok());
    return std::move(table).value();
}

} // namespace

TEST_CASE("TabTable splits records and fields") {
    const auto table = parseOk("Class\tDescription\r\nKnight\tFights\r\nCleric\tHeals\r\n");
    REQUIRE(table.rowCount() == 3);
    CHECK(table.cell(0, 0) == "Class");
    CHECK(table.cell(1, 1) == "Fights");
    CHECK(table.cell(2, 0) == "Cleric");
    CHECK(table.row(2).size() == 2);
}

TEST_CASE("TabTable keeps empty fields and handles a missing final line break") {
    const auto table = parseOk("a\t\tc\t\r\nlast");
    REQUIRE(table.rowCount() == 2);
    REQUIRE(table.row(0).size() == 4);
    CHECK(table.cell(0, 1).empty());
    CHECK(table.cell(0, 2) == "c");
    CHECK(table.cell(0, 3).empty());
    CHECK(table.cell(1, 0) == "last");
}

TEST_CASE("TabTable returns an empty cell past the end of a row") {
    const auto table = parseOk("a\tb\r\n");
    CHECK(table.cell(0, 5).empty());
}

TEST_CASE("TabTable keeps empty rows except a trailing line break") {
    const auto table = parseOk("a\r\n\r\nb\r\n");
    REQUIRE(table.rowCount() == 3);
    CHECK(table.row(1).size() == 1);
    CHECK(table.cell(1, 0).empty());
    CHECK(parseOk("").rowCount() == 0);
}

TEST_CASE("TabTable reads quoted fields with tabs and line breaks") {
    const auto table = parseOk("1\t\"Dear hero,\n\nCome\tquickly.\"\tend\r\n2\tx\r\n");
    REQUIRE(table.rowCount() == 2);
    CHECK(table.cell(0, 1) == "Dear hero,\n\nCome\tquickly.");
    CHECK(table.cell(0, 2) == "end");
    CHECK(table.cell(1, 1) == "x");
}

TEST_CASE("TabTable unescapes doubled quotes") {
    const auto table = parseOk("\"Hermit \"\"no snow\"\"\"\t\"\"\"Sell Weapons\"\"\"\r\n");
    CHECK(table.cell(0, 0) == "Hermit \"no snow\"");
    CHECK(table.cell(0, 1) == "\"Sell Weapons\"");
}

TEST_CASE("TabTable keeps quotes inside unquoted fields and text after a closing quote") {
    const auto table = parseOk("say \"hi\"\t\"a\"b\r\n");
    CHECK(table.cell(0, 0) == "say \"hi\"");
    CHECK(table.cell(0, 1) == "ab");
}

TEST_CASE("TabTable accepts bare LF record ends") {
    const auto table = parseOk("a\tb\nc\td\n");
    REQUIRE(table.rowCount() == 2);
    CHECK(table.cell(1, 1) == "d");
}

TEST_CASE("TabTable keeps single-byte characters as they are") {
    const auto table = parseOk("Hermit\x92s Isle \x96 north\r\n");
    CHECK(table.cell(0, 0) == "Hermit\x92s Isle \x96 north");
}

TEST_CASE("TabTable rejects an unterminated quoted field") {
    const auto table = TabTable::parse("a\t\"never closed\r\nb\r\n", "broken.txt");
    REQUIRE_FALSE(table.ok());
    CHECK(table.error().context.find("broken.txt") != std::string::npos);
}

TEST_CASE("cellReal reads numbers with a decimal point") {
    CHECK(mm6r::data::cellReal("1.5") == doctest::Approx(1.5));
    CHECK(mm6r::data::cellReal(" 10 ") == doctest::Approx(10.0));
    CHECK_FALSE(mm6r::data::cellReal("Val").has_value());
    CHECK_FALSE(mm6r::data::cellReal("").has_value());
}

TEST_CASE("cellNumber reads whole numbers and nothing else") {
    CHECK(mm6r::data::cellNumber("42") == 42);
    CHECK(mm6r::data::cellNumber(" 7 ") == 7);
    CHECK(mm6r::data::cellNumber("-3") == -3);
    CHECK_FALSE(mm6r::data::cellNumber("").has_value());
    CHECK_FALSE(mm6r::data::cellNumber("#").has_value());
    CHECK_FALSE(mm6r::data::cellNumber("1.5").has_value());
}
