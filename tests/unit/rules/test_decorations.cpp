#include "mm6r/rules/decorations.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

namespace {

mm6r::rules::DecorationContents mm6Contents() {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto rules = mm6r::rules::parseDecorationContents(text, "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

} // namespace

TEST_CASE("decorationContents: the exe's events, variables and slots") {
    const auto rules = mm6Contents();
    CHECK(rules.firstEvent == 400);
    CHECK(rules.firstVariable == 75);
    CHECK(rules.slots == 124);
    CHECK(rules.kinds.size() == 10);
    CHECK(rules.kindOf(1) == nullptr);
}

TEST_CASE("a barrel or a keg is empty three times in ten, else one of seven liquids") {
    const auto rules = mm6Contents();
    const auto* barrel = rules.kindOf(163);
    REQUIRE(barrel != nullptr);
    CHECK(rules.kindOf(164) == barrel);
    CHECK(mm6r::rules::startingContent(*barrel, 0, 0) == 10);
    CHECK(mm6r::rules::startingContent(*barrel, 29, 0) == 10);
    CHECK(mm6r::rules::startingContent(*barrel, 30, 0) == 11);
    CHECK(mm6r::rules::startingContent(*barrel, 45, 0) == 12);
    CHECK(mm6r::rules::startingContent(*barrel, 89, 0) == 16);
    CHECK(mm6r::rules::startingContent(*barrel, 99, 0) == 17);
}

TEST_CASE("a cauldron steams one time in five, else it is magical") {
    const auto rules = mm6Contents();
    const auto* cauldron = rules.kindOf(182);
    REQUIRE(cauldron != nullptr);
    CHECK(mm6r::rules::startingContent(*cauldron, 19, 0) == 19);
    CHECK(mm6r::rules::startingContent(*cauldron, 20, 0) == 23);
}

TEST_CASE("a crystal's second half spreads over ten values by a second roll") {
    const auto rules = mm6Contents();
    const auto* crystal = rules.kindOf(118);
    REQUIRE(crystal != nullptr);
    CHECK(mm6r::rules::startingContent(*crystal, 49, 7) == 47);
    CHECK(mm6r::rules::startingContent(*crystal, 50, 0) == 48);
    CHECK(mm6r::rules::startingContent(*crystal, 50, 13) == 51);
    CHECK(mm6r::rules::startingContent(*crystal, 99, 9) == 57);
}

TEST_CASE("decorationContents may be left out, and a broken one is refused") {
    const auto none = mm6r::rules::parseDecorationContents("{}", "test");
    REQUIRE(none.ok());
    CHECK(none.value().kinds.empty());
    CHECK_FALSE(
        mm6r::rules::parseDecorationContents(R"({"decorationContents": {"firstEvent": 400}})", "test").ok());
    CHECK_FALSE(mm6r::rules::parseDecorationContents(
                    R"({"decorationContents": {"firstEvent": 400, "firstVariable": 75, "slots": 124,
                        "kinds": [{"decorations": [163], "contents": []}]}})",
                    "test")
                    .ok());
}
