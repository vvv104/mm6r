#include "mm6r/rules/hit_marks.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

TEST_CASE("hitMarks: the exe's mark of a hit, larger the more it hurt, up the monster by its kind") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto rules = mm6r::rules::parseHitMarks(text, "mm6.json");
    REQUIRE(rules.ok());
    const auto& marks = rules.value();
    CHECK_FALSE(marks.group.empty());
    CHECK(marks.sizeOf(0) == 0.0f); // no harm, no mark
    CHECK(marks.sizeOf(-5) == 0.0f);
    CHECK(marks.sizeOf(1) == doctest::Approx(0.1f));
    CHECK(marks.sizeOf(3) == doctest::Approx(0.12f));
    CHECK(marks.sizeOf(6) == doctest::Approx(0.3f));
    CHECK(marks.sizeOf(25) == doctest::Approx(0.5f));
    CHECK(marks.sizeOf(75) == doctest::Approx(0.65f));
    CHECK(marks.sizeOf(100) == doctest::Approx(0.6f));
    CHECK(marks.sizeOf(5000) == doctest::Approx(0.6f));
    for (const auto* element : {"cold", "electricity", "fire", "poison"}) {
        CHECK(marks.elements.contains(element));
    }
    CHECK(marks.elementSize == doctest::Approx(1.0f));
    CHECK(marks.heightOn(1, 100.0f) == doctest::Approx(80.0f));
    CHECK(marks.heightOn(10, 100.0f) == doctest::Approx(72.0f));
    CHECK(marks.heightOn(35, 100.0f) == doctest::Approx(336.0f));
}

TEST_CASE("hitMarks: none gives no marks; a wrong one is an error") {
    const auto none = mm6r::rules::parseHitMarks("{}", "x.json");
    REQUIRE(none.ok());
    CHECK(none.value().group.empty());
    CHECK(none.value().sizeOf(10) == 0.0f);
    CHECK_FALSE(mm6r::rules::parseHitMarks(R"({"hitMarks": []})", "x.json").ok());
    CHECK_FALSE(
        mm6r::rules::parseHitMarks(
            R"({"hitMarks": {"group": "a", "rise": 1, "sizes": [[5, 1, 1], [5, 1, 1]], "lower": []}})",
            "x.json")
            .ok());
}
