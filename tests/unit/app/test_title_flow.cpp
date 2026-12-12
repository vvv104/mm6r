#include "mm6r/app/title_flow.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

using mm6r::Vec2;
using mm6r::app::TitleFlow;

TEST_CASE("the title's layout: the exe's videos, buttons and story window") {
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "title.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto layout = mm6r::app::parseTitleLayout(text, "title.json");
    REQUIRE(layout.ok());
    const auto& title = layout.value();
    REQUIRE(title.intro.size() == 3);
    CHECK(title.intro[2] == "MM6Intro");
    CHECK(title.titleButtons[0].position == Vec2(482.0f, 9.0f));
    CHECK(title.titleButtons[0].key == mm6r::platform::Key::N);
    CHECK_FALSE(title.titleButtons[3].key.has_value());
    CHECK(title.titleButtons[3].contains(Vec2(500.0f, 210.0f)));
    CHECK_FALSE(title.titleButtons[3].contains(Vec2(500.0f, 240.0f)));
    CHECK(title.hoverLetters.size() == 4);
    CHECK(title.segueButtons[1].key == mm6r::platform::Key::Q);
    CHECK(title.segueButtons[1].pressed == "quick_dn");
    CHECK(title.storySound == 999);
    CHECK(title.colour == 0xECE69CFFU);
    CHECK(title.windowSize == Vec2(512.0f, 320.0f));
    CHECK_FALSE(mm6r::app::parseTitleLayout("{}", "a.json").ok());
}

TEST_CASE("the lit button's frames go there and back, a step each") {
    CHECK(mm6r::app::hoverFrame(0.0, 0.05, 7) == 0);
    CHECK(mm6r::app::hoverFrame(0.051, 0.05, 7) == 1);
    CHECK(mm6r::app::hoverFrame(0.301, 0.05, 7) == 6);
    CHECK(mm6r::app::hoverFrame(0.351, 0.05, 7) == 5);
    CHECK(mm6r::app::hoverFrame(0.601, 0.05, 7) == 0);
    CHECK(mm6r::app::hoverFrame(0.651, 0.05, 7) == 1);
}

TEST_CASE("the story waits, then scrolls a pixel a step, to its end") {
    CHECK(mm6r::app::scrolled(28.9, 29.0, 0.05, 580) == 0);
    CHECK(mm6r::app::scrolled(29.0, 29.0, 0.05, 580) == 1);
    CHECK(mm6r::app::scrolled(29.051, 29.0, 0.05, 580) == 2);
    CHECK(mm6r::app::scrolled(1000.0, 29.0, 0.05, 580) == 580);
}

TEST_CASE("the screens before the game: intro, title, segue, and what comes of them") {
    TitleFlow flow(3);
    CHECK(flow.stage() == TitleFlow::Stage::Intro);
    flow.videoEnded();
    CHECK(flow.video() == 1);
    // Escape skips the rest of the intro.
    flow.escape();
    CHECK(flow.stage() == TitleFlow::Stage::Title);
    flow.escape();
    CHECK(flow.stage() == TitleFlow::Stage::Title);
    // Load opens the Load window; Escape there is back to the title.
    flow.choose(TitleFlow::Choice::Load);
    CHECK(flow.stage() == TitleFlow::Stage::Load);
    flow.escape();
    CHECK(flow.stage() == TitleFlow::Stage::Title);
    flow.choose(TitleFlow::Choice::Credits);
    CHECK(flow.stage() == TitleFlow::Stage::Credits);
    flow.videoEnded();
    CHECK(flow.stage() == TitleFlow::Stage::Title);
    flow.choose(TitleFlow::Choice::New);
    CHECK(flow.stage() == TitleFlow::Stage::Segue);
    flow.escape();
    CHECK(flow.stage() == TitleFlow::Stage::Title);
    flow.choose(TitleFlow::Choice::New);
    flow.start(TitleFlow::Start::QuickStart);
    CHECK(flow.stage() == TitleFlow::Stage::Done);
    CHECK(flow.outcome() == TitleFlow::Outcome::QuickStart);

    TitleFlow none(0);
    CHECK(none.stage() == TitleFlow::Stage::Title);
    none.choose(TitleFlow::Choice::Exit);
    CHECK(none.stage() == TitleFlow::Stage::Done);
    CHECK(none.outcome() == TitleFlow::Outcome::Quit);

    TitleFlow played(1);
    played.videoEnded();
    CHECK(played.stage() == TitleFlow::Stage::Title);
}
