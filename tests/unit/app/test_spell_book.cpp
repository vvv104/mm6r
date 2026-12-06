#include "mm6r/app/spell_book.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

using mm6r::Vec2;

TEST_CASE("the spellbook's layout: the exe's places of the spells of each school and of the tabs") {
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "spell_book.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto layout = mm6r::app::parseSpellBookLayout(text, "spell_book.json");
    REQUIRE(layout.ok());
    const auto& book = layout.value();
    REQUIRE(book.slots.size() == 9);
    REQUIRE(book.prefixes.size() == 9);
    CHECK(book.schoolNames.size() == 9);
    // The first spell of fire at the top in the middle, right of the school's picture.
    CHECK(book.slots[0][0] == Vec2(198.0f, 32.0f));
    CHECK(book.emblem == Vec2(48.0f, 18.0f));
    // The attack spell's button (ours) beside the quick spell's, left of it.
    CHECK(book.attackTab.y == book.spellTab.y);
    CHECK(book.attackTab.x < book.spellTab.x);
    // Each name in a box under its spell, the lines of the bottom row nearer.
    REQUIRE(book.names.size() == 9);
    CHECK(book.names[0][0].y > book.slots[0][0].y);
    CHECK(book.nameWidth > 0.0f);
    CHECK(book.nameLineLess[8] > book.nameLineLess[0]);
    CHECK(book.picture(0, 0) == "fire000");
    CHECK(book.picture(0, 1) == "fire001");
    CHECK(book.picture(8, 11) == "dark011");
    CHECK(book.picture(9, 1).empty());
    // The open school's tab stands out to the left.
    CHECK(book.tab(2, true).x < book.tab(2, false).x);
    CHECK(book.tab(2, true).y == doctest::Approx(book.tabY + (2.0f * book.tabStep)));
}

TEST_CASE("the spellbook's layout needs every school whole") {
    CHECK_FALSE(mm6r::app::parseSpellBookLayout("{}", "x.json").ok());
    CHECK_FALSE(
        mm6r::app::parseSpellBookLayout(
            R"({"book": [8, 8], "emblem": [1, 1], "slotSize": [1, 1], "spellTab": [1, 1], "attackTab": [1, 1],
                        "tabs": {"x": 1, "xOther": 1, "y": 1, "step": 1, "buttonX": 1, "size": [1, 1]},
                        "prefixes": ["fire"], "schoolTexts": [87], "slots": [[[1, 1]]]})",
            "x.json")
            .ok());
}
