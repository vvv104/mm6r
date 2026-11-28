#include "mm6r/ui/text_pattern.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>

using mm6r::ui::filledPattern;

TEST_CASE("filledPattern: each code filled in order, the rest kept") {
    CHECK(filledPattern("%s the %s", {"Roderick", "Paladin"}) == "Roderick the Paladin");
    CHECK(filledPattern("You need %d more to reach %u.", {"12", "3"}) == "You need 12 more to reach 3.");
    CHECK(filledPattern("%lu %s, %lu %s", {"1", "Day", "5", "Hours"}) == "1 Day, 5 Hours");
    CHECK(filledPattern("%s and %s", {"one"}) == "one and %s");
    CHECK(filledPattern("100%", {"x"}) == "100%");
}
