#include "mm6r/app/content_hint.h"
#include "mm6r/ui/coloured_text.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

using mm6r::app::ContentGain;
using mm6r::app::contentHint;

TEST_CASE("contentHint colours the word of the liquid") {
    CHECK(contentHint("Barrel of Red liquid", "Red liquid grants Might.", 0xFF4040FFU, std::nullopt) ==
          "Barrel of " + mm6r::ui::coloured("Red", 0xFF4040FFU) + " liquid");
    CHECK(contentHint("Steaming Brew", "Steaming liquid grants Fire Resistance.", 0xFF8040FFU,
                      std::nullopt) == mm6r::ui::coloured("Steaming", 0xFF8040FFU) + " Brew");
}

TEST_CASE("contentHint names what a known content gives") {
    CHECK(contentHint("Barrel of Red liquid", "Red liquid grants Might.", std::nullopt,
                      ContentGain{.value = 1, .name = "Might"}) == "Barrel of Red liquid (+1 Might)");
}

TEST_CASE("contentHint leaves a topic without a note or a colour as it is") {
    CHECK(contentHint("Empty Barrel", "", std::nullopt, std::nullopt) == "Empty Barrel");
    CHECK(contentHint("Cook Pot", "", 0xFFFFFFFFU, std::nullopt) == "Cook Pot");
    CHECK(contentHint("Barrel of Red liquid", "Blue liquid grants Personality.", 0xFF4040FFU, std::nullopt) ==
          "Barrel of Red liquid");
}

TEST_CASE("ui/content_colours.json colours the liquids and the brews") {
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "content_colours.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto colours = mm6r::app::parseContentColours(text, "content_colours.json");
    REQUIRE(colours.ok());
    CHECK(colours.value().byEvent.size() == 12);
    CHECK(colours.value().byEvent.at(411) == 0xFF4040FFU);
    CHECK_FALSE(colours.value().byEvent.contains(410));
    CHECK_FALSE(mm6r::app::parseContentColours(R"({"411": "red"})", "test").ok());
    CHECK_FALSE(mm6r::app::parseContentColours(R"({"x": "#FF0000"})", "test").ok());
}
