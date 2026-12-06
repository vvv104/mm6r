#include "mm6r/app/info_popup.h"

#include <doctest/doctest.h>

using mm6r::Vec2;
using mm6r::app::healthBar;
using mm6r::app::spellCardPlace;

TEST_CASE(
    "the card of a spell stands under the pointer in the upper screen, else at the top, on the screen") {
    CHECK(spellCardPlace(100.0f, 150.0f) == Vec2(90.0f, 130.0f));
    CHECK(spellCardPlace(250.0f, 150.0f) == Vec2(90.0f, 280.0f));
    CHECK(spellCardPlace(251.0f, 150.0f) == Vec2(90.0f, 30.0f));
    // Too high to fit under the pointer: above it, not above the screen.
    CHECK(spellCardPlace(240.0f, 300.0f) == Vec2(90.0f, 0.0f));
    CHECK(spellCardPlace(200.0f, 260.0f) == Vec2(90.0f, 0.0f));
    CHECK(spellCardPlace(100.0f, 400.0f) == Vec2(90.0f, 0.0f));
}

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
