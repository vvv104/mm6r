#include "mm6r/app/loading_screen.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

using mm6r::Vec2;
using mm6r::app::LoadingShown;

namespace {

mm6r::app::LoadingLayout layout() {
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "loading.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return mm6r::app::parseLoadingLayout(text, "loading.json").value();
}

} // namespace

TEST_CASE("the loading screen's layout: the exe's pictures, places and steps") {
    const auto loading = layout();
    CHECK(loading.picture == "loading.pcx");
    CHECK(loading.casterAt == Vec2(122.0f, 151.0f));
    CHECK(loading.targetAt == Vec2(449.0f, 56.0f));
    CHECK(loading.indoorSteps == 32);
    CHECK(loading.outdoorSteps == 21);
    CHECK_FALSE(mm6r::app::parseLoadingLayout("{}", "a.json").ok());
}

TEST_CASE("the caster lights the spell, the ball flies, the target is struck (the exe's)") {
    const auto loading = layout();
    constexpr float kWidth = 29.0f;
    auto shown = mm6r::app::loadingShown(loading, 0, 21, kWidth);
    CHECK(shown.what == LoadingShown::What::Caster);
    CHECK(shown.frame == 0);
    CHECK(shown.at == Vec2(122.0f, 151.0f));
    CHECK(mm6r::app::loadingShown(loading, 1, 21, kWidth).frame == 1);
    // The ball's first place: 205 + (303 - 2 x 29) / 18, cut to whole pixels.
    shown = mm6r::app::loadingShown(loading, 2, 21, kWidth);
    CHECK(shown.what == LoadingShown::What::Ball);
    CHECK(shown.at == Vec2(218.0f, 173.0f));
    // Its last, a step before the target is struck.
    shown = mm6r::app::loadingShown(loading, 19, 21, kWidth);
    CHECK(shown.what == LoadingShown::What::Ball);
    CHECK(shown.at == Vec2(450.0f, 183.0f));
    shown = mm6r::app::loadingShown(loading, 20, 21, kWidth);
    CHECK(shown.what == LoadingShown::What::Target);
    CHECK(shown.frame == 0);
    CHECK(shown.at == Vec2(449.0f, 56.0f));
    CHECK(mm6r::app::loadingShown(loading, 21, 21, kWidth).frame == 1);
}

TEST_CASE("the step shown follows the loading, no faster than the least time") {
    // Loaded at once: a step each 1.5 / 21 seconds.
    CHECK(mm6r::app::loadingStep(1.0f, 0.0, 1.5, 21) == 0);
    CHECK(mm6r::app::loadingStep(1.0f, 0.75, 1.5, 21) == 10);
    CHECK(mm6r::app::loadingStep(1.0f, 10.0, 1.5, 21) == 21);
    // Loading slowly: as far as it has come.
    CHECK(mm6r::app::loadingStep(0.5f, 10.0, 1.5, 21) == 10);
}
