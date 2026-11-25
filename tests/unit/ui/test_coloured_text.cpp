#include "mm6r/ui/coloured_text.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::ui::coloured;
using mm6r::ui::colouredRuns;

TEST_CASE("colouredRuns splits a text into runs of its colours") {
    const auto text = "House: " + coloured("Maria", 0x9FD8FFFF) + " (" + coloured("Quest", 0xFFF29FFF) + ")";
    const auto runs = colouredRuns(text, 0xFFFFFFFF);
    REQUIRE(runs.size() == 5);
    CHECK(runs[0].text == "House: ");
    CHECK(runs[0].colour == 0xFFFFFFFFU);
    CHECK(runs[1].text == "Maria");
    CHECK(runs[1].colour == 0x9FD8FFFFU);
    CHECK(runs[2].text == " (");
    CHECK(runs[3].text == "Quest");
    CHECK(runs[3].colour == 0xFFF29FFFU);
    CHECK(runs[4].text == ")");
    CHECK(runs[4].colour == 0xFFFFFFFFU);
}

TEST_CASE("colouredRuns keeps a plain text whole and drops a broken mark") {
    const auto plain = colouredRuns("Town Hall", 0x112233FF);
    REQUIRE(plain.size() == 1);
    CHECK(plain[0].text == "Town Hall");
    CHECK(plain[0].colour == 0x112233FFU);
    CHECK(colouredRuns("", 0).empty());
    const auto broken = colouredRuns(std::string("ab") + mm6r::ui::kColourMark + "12", 0xFFFFFFFF);
    REQUIRE(broken.size() == 1);
    CHECK(broken[0].text == "ab");
}
