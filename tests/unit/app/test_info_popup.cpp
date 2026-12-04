#include "mm6r/app/info_popup.h"

#include <doctest/doctest.h>

using mm6r::app::healthBar;

TEST_CASE("healthBar is as long as the full hit points, 25 to 200, filled as far as the hit points go") {
    const auto full = healthBar(80, 80);
    CHECK(full.length == 80);
    CHECK(full.filled == 80);
    CHECK(full.fill == "mhp_grn");
    CHECK(healthBar(5, 10).length == 25);
    CHECK(healthBar(5, 10).filled == 12);
    CHECK(healthBar(300, 300).length == 200);
    CHECK(healthBar(150, 300).filled == 100);
    CHECK(healthBar(0, 80).filled == 0);
}

TEST_CASE("healthBar is green above 0.67 of the full hit points, yellow above 0.34, red below") {
    CHECK(healthBar(68, 100).fill == "mhp_grn");
    CHECK(healthBar(67, 100).fill == "mhp_yel");
    CHECK(healthBar(35, 100).fill == "mhp_yel");
    CHECK(healthBar(34, 100).fill == "mhp_red");
    CHECK(healthBar(0, 100).fill == "mhp_red");
}
