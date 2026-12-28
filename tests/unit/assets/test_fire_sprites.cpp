#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/fire_sprites.h"

#include <doctest/doctest.h>

#include <array>
#include <format>
#include <vector>

#include "support/data_path.h"

using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

constexpr Rgba8 kWood{.r = 60, .g = 40, .b = 20, .a = 255};
constexpr Rgba8 kDark{.r = 40, .g = 30, .b = 15, .a = 255};
constexpr Rgba8 kFire{.r = 250, .g = 150, .b = 40, .a = 255};

// A torch 12 x 20: a shaft 4 wide at x 4..7 from row 10 down, its top two
// rows 6 wide at x 3..8; a flame over it from row `flameTop` to row 11, of
// colour `shade`, and its light flickering on the shaft's middle at row 10.
Image torch(std::uint32_t flameTop, std::uint8_t shade) {
    Image image(12, 20);
    for (std::uint32_t y = 10; y < 20; ++y) {
        const std::uint32_t from = y < 12 ? 3 : 4;
        const std::uint32_t to = y < 12 ? 9 : 8;
        for (std::uint32_t x = from; x < to; ++x) {
            image.at(x, y) = y == 10 && x == 4 ? kDark : kWood;
        }
    }
    for (std::uint32_t y = flameTop; y < 12; ++y) {
        for (std::uint32_t x = 4; x < 8; ++x) {
            if (y < 10 || (y < 12 && (x == 5 || x == 6) && y == 10)) {
                image.at(x, y) = {.r = 255, .g = shade, .b = 0, .a = 255};
            }
        }
    }
    return image;
}

} // namespace

TEST_CASE("flameSeat: the flame over the shaft's top, its width and how tall the flame is") {
    const std::array frames{torch(2, 100), torch(1, 160), torch(3, 220)};
    const auto seat = mm6r::assets::flameSeat(frames);
    REQUIRE(seat.has_value());
    CHECK(seat->top == doctest::Approx(10.0f));  // the shaft's first unchanging row under the flame
    CHECK(seat->head == doctest::Approx(6.0f));  // its top rows 6 wide
    CHECK(seat->x == doctest::Approx(6.0f));     // the middle of x 3..8
    CHECK(seat->flame == doctest::Approx(9.0f)); // from row 1 to row 10
}

TEST_CASE("flameSeat: none without a change or without a shaft under it") {
    const std::array still{torch(2, 100), torch(2, 100)};
    CHECK_FALSE(mm6r::assets::flameSeat(still).has_value());
    Image flame(4, 4);
    Image other(4, 4);
    flame.at(1, 1) = {.r = 255, .g = 100, .b = 0, .a = 255};
    other.at(1, 1) = {.r = 255, .g = 200, .b = 0, .a = 255};
    const std::array alone{flame, other};
    CHECK_FALSE(mm6r::assets::flameSeat(alone).has_value());
}

TEST_CASE("withoutFlame: the flame gone, its light on the shaft's top filled from beside it") {
    const std::array frames{torch(2, 100), torch(1, 160), torch(3, 220)};
    const auto out = mm6r::assets::withoutFlame(frames[0], frames);
    CHECK(out.at(5, 4).a == 0); // the flame
    CHECK(out.at(4, 9).a == 0);
    CHECK(out.at(5, 10).a == 255); // flickering between unchanging pixels of its row: kept
    CHECK(out.at(5, 10).r == kDark.r);
    CHECK(out.at(6, 10).r == kWood.r); // the nearest unchanging one, x 7
    CHECK(out.at(4, 15) == kWood);     // the shaft as it was
}

TEST_CASE("flameSeat: the original's wooden torch burns on the top of its shaft" *
          doctest::skip(!mm6r::test::hasData())) {
    auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    std::vector<Image> frames;
    for (int i = 1; i <= 10; ++i) {
        auto frame = catalog.value().sprite(std::format("torch{:02d}", i));
        REQUIRE(frame.ok());
        frames.push_back(std::move(frame).value());
    }
    const auto seat = mm6r::assets::flameSeat(frames);
    REQUIRE(seat.has_value());
    // Measured on its pictures, 64 x 128: the shaft's top at row 54, 11 wide
    // about x 32, the flame up to row 1.
    CHECK(seat->top == doctest::Approx(54.0f));
    CHECK(seat->head == doctest::Approx(11.0f).epsilon(0.1));
    CHECK(seat->x == doctest::Approx(32.0f).epsilon(0.05));
    CHECK(seat->flame == doctest::Approx(53.0f));
    // Without its flame nothing of it is left above the shaft.
    const auto bare = mm6r::assets::withoutFlame(frames.front(), frames);
    for (std::uint32_t y = 0; y < 54; ++y) {
        for (std::uint32_t x = 0; x < bare.width(); ++x) {
            REQUIRE(bare.at(x, y).a == 0);
        }
    }
}

TEST_CASE("steadyWithoutFlame: what every frame has kept in its darkest colour, fire above the seat taken") {
    // 6 x 6: logs at rows 3..5 glowing brighter and darker by frame; a flame
    // over them at rows 0..2, its middle column in every frame; an iron chain
    // at x 0 in every frame, lit by the flame in one.
    std::vector<Image> frames;
    for (int f = 0; f < 3; ++f) {
        Image image(6, 6);
        const auto glow = static_cast<std::uint8_t>(100 + (f * 40));
        for (std::uint32_t y = 3; y < 6; ++y) {
            for (std::uint32_t x = 1; x < 5; ++x) {
                image.at(x, y) = {.r = glow, .g = 30, .b = 10, .a = 255};
            }
        }
        for (std::uint32_t y = 0; y < 3; ++y) {
            image.at(2, y) = {.r = 255, .g = 200, .b = 40, .a = 255};
            if (f == 1) {
                image.at(3, y) = {.r = 250, .g = 150, .b = 20, .a = 255};
            }
            image.at(0, y) = f == 2 ? Rgba8{.r = 110, .g = 80, .b = 60, .a = 255}
                                    : Rgba8{.r = 50, .g = 50, .b = 60, .a = 255};
        }
        // A tongue licking past the logs' side in one frame.
        if (f == 0) {
            image.at(5, 4) = {.r = 255, .g = 180, .b = 30, .a = 255};
        }
        frames.push_back(std::move(image));
    }
    const auto steady = mm6r::assets::steadyWithoutFlame(frames, 3.0f);
    REQUIRE(steady.width() == 6);
    REQUIRE(steady.height() == 6);
    // The logs in their darkest frame's glow.
    CHECK(steady.at(1, 4).r == 100);
    CHECK(steady.at(4, 5).a == 255);
    // The flame gone, even its middle every frame has; the tongue too.
    CHECK(steady.at(2, 0).a == 0);
    CHECK(steady.at(2, 2).a == 0);
    CHECK(steady.at(3, 1).a == 0);
    CHECK(steady.at(5, 4).a == 0);
    // The chain kept, dark.
    CHECK(steady.at(0, 1).a == 255);
    CHECK(steady.at(0, 1).r == 50);
}

TEST_CASE("parseFireKinds reads the kinds of fire, their seats where given") {
    const auto kinds = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "torch01", "burns": "rag"},
                      {"group": "cmpfyr00", "burns": "flame", "top": 56, "width": 22, "x": 50.5,
                       "bottom": 104, "spread": 56, "notch": 8, "stick": 4, "light": 1100}]})",
        "fires.json");
    REQUIRE(kinds.ok());
    REQUIRE(kinds.value().size() == 2);
    CHECK(kinds.value()[0].group == "torch01");
    CHECK(kinds.value()[0].rag);
    CHECK_FALSE(kinds.value()[0].top.has_value());
    CHECK_FALSE(kinds.value()[1].rag);
    CHECK(kinds.value()[1].top == 56.0f);
    CHECK(kinds.value()[1].width == 22.0f);
    CHECK(kinds.value()[1].x == 50.5f);
    CHECK(kinds.value()[1].bottom == 104.0f);
    CHECK(kinds.value()[1].spread == 56.0f);
    CHECK(kinds.value()[1].notch == 8.0f);
    CHECK(kinds.value()[1].stick == 4.0f);
    CHECK(kinds.value()[1].light == 1100.0f);
    CHECK_FALSE(kinds.value()[0].bottom.has_value());
    CHECK_FALSE(kinds.value()[1].ceiling.has_value());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(
            R"({"fires": [{"group": "a", "burns": "flame", "top": 50, "bottom": 40, "spread": 9}]})", "f")
            .ok());
    // A ceiling the flame stops at (a pot over it): above the top.
    const auto pot = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 50, "ceiling": 30}]})", "f");
    REQUIRE(pot.ok());
    CHECK(pot.value()[0].ceiling == 30.0f);
    // A flame lifted off its seat (over a bowl's rim), with its top.
    const auto bowl = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 50, "lift": 3}]})", "f");
    REQUIRE(bowl.ok());
    CHECK(bowl.value()[0].lift == 3.0f);
    CHECK_FALSE(pot.value()[0].lift.has_value());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "lift": 3}]})", "f")
            .ok());
    // A flame wider where it leaves its seat (along a burning rock's top),
    // with its top; and one burning faster, on any.
    const auto rock = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 50, "mouth": 34, "pace": 1.8, "free": true},
                      {"group": "b", "burns": "rag", "pace": 0.5}]})",
        "f");
    REQUIRE(rock.ok());
    // A free flame, not a cone; none, a cone.
    CHECK(rock.value()[0].free);
    CHECK_FALSE(rock.value()[1].free);
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "top": 50, "free": 1}]})", "f")
                    .ok());
    CHECK(rock.value()[0].mouth == 34.0f);
    CHECK(rock.value()[0].pace == 1.8f);
    CHECK(rock.value()[1].pace == 0.5f);
    CHECK_FALSE(rock.value()[1].mouth.has_value());
    CHECK_FALSE(bowl.value()[0].pace.has_value());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "mouth": 34}]})", "f")
            .ok());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "rag", "pace": 0}]})", "f").ok());
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "top": 50, "ceiling": 50}]})", "f")
                    .ok());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "ceiling": 10}]})", "f")
            .ok());
    // Errors name the place.
    const auto bad =
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "oil"}]})", "fires.json");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().context.find("fires[0].burns") != std::string::npos);
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "width": 3}]})", "f")
            .ok());
    CHECK_FALSE(mm6r::assets::parseFireKinds("[]", "f").ok());
}

TEST_CASE("parseObjectLights reads the lights of burning objects, none without them") {
    const auto lights = mm6r::assets::parseObjectLights(
        R"({"fires": [], "objects": [{"object": 1050, "light": 900, "ball": true},
                                     {"object": 1051, "light": 2000, "strength": 2.5}]})",
        "fires.json");
    REQUIRE(lights.ok());
    REQUIRE(lights.value().size() == 2);
    CHECK(lights.value()[0].object == 1050);
    CHECK(lights.value()[0].light == 900.0f);
    CHECK(lights.value()[0].strength == 1.0f);
    CHECK(lights.value()[1].strength == 2.5f);
    CHECK(lights.value()[0].ball);
    CHECK_FALSE(lights.value()[1].ball);
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "ball": 1}]})", "f").ok());
    const auto none = mm6r::assets::parseObjectLights(R"({"fires": []})", "f");
    REQUIRE(none.ok());
    CHECK(none.value().empty());
    CHECK_FALSE(mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1050}]})", "f").ok());
    CHECK_FALSE(mm6r::assets::parseObjectLights(R"({"objects": [{"object": -1, "light": 9}]})", "f").ok());
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "strength": 0}]})", "f")
            .ok());
    const auto bad = mm6r::assets::parseObjectLights(R"({"objects": [{"light": 9}]})", "fires.json");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().context.find("objects[0].object") != std::string::npos);
}

TEST_CASE("parseObjectLights reads a burst drawn as a ball's, swelling to `grow` times its size") {
    const auto lights = mm6r::assets::parseObjectLights(
        R"({"objects": [{"object": 1051, "light": 2000, "burstOf": 1050, "grow": 2}]})", "fires.json");
    REQUIRE(lights.ok());
    REQUIRE(lights.value().size() == 1);
    CHECK(lights.value()[0].burstOf == std::optional<std::uint16_t>{1050});
    CHECK(lights.value()[0].grow == 2.0f);
    const auto plain = mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9}]})", "f");
    REQUIRE(plain.ok());
    CHECK_FALSE(plain.value()[0].burstOf.has_value());
    // `grow` only with `burstOf`, and 1 or more.
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "grow": 2}]})", "f").ok());
    CHECK_FALSE(mm6r::assets::parseObjectLights(
                    R"({"objects": [{"object": 1, "light": 9, "burstOf": 2, "grow": 0.5}]})", "f")
                    .ok());
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "burstOf": -2}]})", "f")
            .ok());
}

TEST_CASE("underPot keeps the pot, takes the flame out by its place, the logs steady") {
    Image frame(12, 12);
    Image steady(12, 12);
    for (std::uint32_t y = 0; y < 12; ++y) {
        for (std::uint32_t x = 0; x < 12; ++x) {
            frame.at(x, y) = kFire;
        }
    }
    for (std::uint32_t x = 0; x < 12; ++x) {
        steady.at(x, 10) = kWood;
    }
    const auto out = mm6r::assets::underPot(frame, steady, 4.0f, 8.0f, 6.0f, 3.0f);
    // Over the ceiling as the frame, fire's colours and all (a pot's glints).
    CHECK(out.at(6, 2).r == kFire.r);
    CHECK(out.at(6, 2).a == 255);
    // Between, the middle columns empty, those aside kept (a tripod's legs).
    CHECK(out.at(6, 5).a == 0);
    CHECK(out.at(4, 7).a == 0);
    CHECK(out.at(1, 5).a == 255);
    CHECK(out.at(11, 7).a == 255);
    // From the top down the steady logs.
    CHECK(out.at(6, 9).a == 0);
    CHECK(out.at(6, 10).r == kWood.r);
    CHECK(mm6r::assets::underPot(frame, Image(3, 3), 4.0f, 8.0f, 6.0f, 3.0f).empty());
}

TEST_CASE("underPot rounds the pot's flat bottom, its corners cut away") {
    Image frame(20, 20);
    Image steady(20, 20);
    for (std::uint32_t y = 4; y < 12; ++y) {
        for (std::uint32_t x = 4; x < 16; ++x) {
            frame.at(x, y) = kDark; // a pot ending flat at row 11
        }
    }
    const auto out = mm6r::assets::underPot(frame, steady, 12.0f, 16.0f, 10.0f, 8.0f);
    CHECK(out.at(9, 11).a == 255); // the middle of its bottom kept
    CHECK(out.at(10, 11).a == 255);
    CHECK(out.at(4, 11).a == 0); // the corners gone
    CHECK(out.at(15, 11).a == 0);
    CHECK(out.at(4, 4).a == 255); // its sides higher up kept
    CHECK(out.at(15, 4).a == 255);
}

TEST_CASE("notchedTop under a pot touches only its rows and columns") {
    Image image(16, 12);
    for (std::uint32_t y = 0; y < 12; ++y) {
        for (std::uint32_t x = 0; x < 16; ++x) {
            image.at(x, y) = kWood;
        }
    }
    const auto cut = mm6r::assets::notchedTop(image, 6.0f, 3.0f, 4.0f, 8.0f, 3.0f, 4.0f);
    for (std::uint32_t x = 0; x < 16; ++x) {
        CHECK(cut.at(x, 1).a == 255); // over `above`: the pot
    }
    CHECK(cut.at(8, 4).a == 0);
    CHECK(cut.at(1, 4).a == 255); // aside: a leg
    CHECK(cut.at(14, 7).a == 255);
}

TEST_CASE("notchedTop cuts a flat top into sticks' ends, slanted down away from the middle") {
    Image image(16, 12);
    image.at(3, 0) = kDark; // a speck over the top, every frame had it
    for (std::uint32_t y = 2; y < 12; ++y) {
        for (std::uint32_t x = 0; x < 16; ++x) {
            image.at(x, y) = kWood;
        }
    }
    const auto cut = mm6r::assets::notchedTop(image, 2.0f, 4.0f, 4.0f, 8.0f);
    // Under the notch all kept; the top row no longer whole.
    for (std::uint32_t x = 0; x < 16; ++x) {
        CHECK(cut.at(x, 6).a == 255);
    }
    int kept = 0;
    for (std::uint32_t x = 0; x < 16; ++x) {
        kept += cut.at(x, 2).a == 255 ? 1 : 0;
    }
    CHECK(kept < 16);
    // Each column cut from the top down, never with a hole under what is kept.
    for (std::uint32_t x = 0; x < 16; ++x) {
        bool seen = false;
        for (std::uint32_t y = 2; y < 12; ++y) {
            seen = seen || cut.at(x, y).a == 255;
            CHECK((cut.at(x, y).a == 255 || !seen));
        }
    }
    // A stick left of the middle falls toward its outer, left side.
    const auto depthAt = [&](std::uint32_t x) {
        std::uint32_t y = 2;
        while (y < 12 && cut.at(x, y).a == 0) {
            ++y;
        }
        return y;
    };
    CHECK(depthAt(4) >= depthAt(7));
    // Nothing kept above the top.
    CHECK(cut.at(3, 0).a == 0);
}
