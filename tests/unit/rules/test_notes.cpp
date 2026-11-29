#include "mm6r/rules/notes.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <set>
#include <string>
#include <vector>

TEST_CASE("notes: the tabs of the book of notes list the exe's notes") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto rules = mm6r::rules::parseNoteTabs(text, "mm6.json");
    REQUIRE(rules.ok());
    REQUIRE(rules.value().tabs.size() == 5);
    // The Fountain Notes list the pools of the sewers (94-96) after the
    // fountains, which Autonote.txt gives no category.
    const std::set<std::int32_t> taken{96, 1, 54, 10};
    CHECK(mm6r::rules::notesOfTab(rules.value(), 1, taken) == std::vector<std::int32_t>{1, 96});
    CHECK(mm6r::rules::notesOfTab(rules.value(), 0, taken) == std::vector<std::int32_t>{54});
    // Note 10 is under no tab.
    for (std::size_t tab = 0; tab < 5; ++tab) {
        const auto shown = mm6r::rules::notesOfTab(rules.value(), tab, taken);
        CHECK(std::ranges::find(shown, 10) == shown.end());
    }
    CHECK(mm6r::rules::notesOfTab(rules.value(), 5, taken).empty());
    CHECK_FALSE(mm6r::rules::parseNoteTabs(R"({"notes": {"tabs": [[1, "a"]]}})", "n.json").ok());
}
