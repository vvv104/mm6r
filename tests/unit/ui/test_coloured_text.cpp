#include "mm6r/ui/coloured_text.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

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

TEST_CASE("wrapRuns breaks coloured runs between words into lines") {
    using mm6r::ui::ColouredRun;
    const auto measure = [](std::string_view text) { return static_cast<float>(text.size()); };
    const std::vector<ColouredRun> runs{{.text = "Home: ", .colour = 1},
                                        {.text = "Maria", .colour = 2},
                                        {.text = " (", .colour = 1},
                                        {.text = "Quest", .colour = 3},
                                        {.text = "), Inn", .colour = 1}};
    const auto lines = mm6r::ui::wrapRuns(runs, 13.0f, measure);
    REQUIRE(lines.size() == 2);
    // "Home: Maria" fits; "(Quest)," is one word of three colours and goes on.
    REQUIRE(lines[0].size() == 2);
    CHECK(lines[0][0].text == "Home: ");
    CHECK(lines[0][1].text == "Maria");
    CHECK(lines[0][1].colour == 2U);
    REQUIRE(lines[1].size() == 3);
    CHECK(lines[1][0].text == "(");
    CHECK(lines[1][1].text == "Quest");
    CHECK(lines[1][1].colour == 3U);
    CHECK(lines[1][2].text == "), Inn");
    CHECK(mm6r::ui::wrapRuns(runs, 100.0f, measure).size() == 1);
    CHECK(mm6r::ui::wrapRuns({}, 10.0f, measure).empty());
}

TEST_CASE("wrapParagraphs: each line break a new line, a blank paragraph an empty line") {
    const auto measure = [](std::string_view text) { return static_cast<float>(text.size()); };
    const std::vector<mm6r::ui::ColouredRun> runs{{.text = "one two\n \nred", .colour = 1},
                                                  {.text = " three", .colour = 2}};
    const auto lines = mm6r::ui::wrapParagraphs(runs, 100.0f, measure);
    REQUIRE(lines.size() == 3);
    REQUIRE(lines[0].size() == 1);
    CHECK(lines[0][0].text == "one two");
    CHECK(lines[1].empty());
    REQUIRE(lines[2].size() == 2);
    CHECK(lines[2][0].text == "red");
    CHECK(lines[2][1].text == " three");
    CHECK(lines[2][1].colour == 2);
}

TEST_CASE("breakAtCommas: lines broken only after a comma outside brackets") {
    const auto measure = [](std::string_view text) { return static_cast<float>(text.size()); };
    const std::string hint =
        "House: Homo Sapiens (Expert Fireworks, Quest), Aaron Strongmun (Expert Swordsmanship)";
    const auto lines = mm6r::ui::breakAtCommas(hint, 0xFFFFFFFF, 50.0f, measure);
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == "House: Homo Sapiens (Expert Fireworks, Quest),");
    CHECK(lines[1] == "Aaron Strongmun (Expert Swordsmanship)");
    // Short enough: one line; a part wider than a line stays whole.
    CHECK(mm6r::ui::breakAtCommas(hint, 0xFFFFFFFF, 200.0f, measure).size() == 1);
    CHECK(
        mm6r::ui::breakAtCommas("Aaron Strongmun (Expert Swordsmanship)", 0xFFFFFFFF, 5.0f, measure).size() ==
        1);
    // The colours kept on each line.
    const auto coloured =
        mm6r::ui::coloured("Bank", 0xFFD700FF) + ", " + mm6r::ui::coloured("Guild", 0x80FF80FF);
    const auto split = mm6r::ui::breakAtCommas(coloured, 0xFFFFFFFF, 6.0f, measure);
    REQUIRE(split.size() == 2);
    CHECK(split[1] == mm6r::ui::coloured("Guild", 0x80FF80FF));
}
