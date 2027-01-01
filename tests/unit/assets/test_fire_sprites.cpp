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

TEST_CASE("framesWithoutFlame: each frame keeps its own glints, its flame filled from the nearest frame") {
    // 4 x 4 over 4 frames: a chain at x 0, rows 0..3, lit differently in
    // each frame; a flame at x 1 over rows 0..1 in frames 0 and 1 only, the
    // chain's link at (1, 1) under it, seen in frames 2 and 3; a flame at x 3
    // over rows 0..1 in every frame; embers at row 3 under the seat (row 2).
    std::vector<Image> frames;
    for (int f = 0; f < 4; ++f) {
        Image image(4, 4);
        const auto lit = static_cast<std::uint8_t>(40 + (f * 20));
        for (std::uint32_t y = 0; y < 4; ++y) {
            image.at(0, y) = {.r = lit, .g = 40, .b = 50, .a = 255};
        }
        image.at(1, 1) = {.r = static_cast<std::uint8_t>(lit + 5), .g = 40, .b = 50, .a = 255};
        if (f < 2) {
            image.at(1, 0) = kFire;
            image.at(1, 1) = kFire;
        }
        image.at(3, 0) = kFire;
        image.at(3, 1) = {.r = 255, .g = 250, .b = 225, .a = 255}; // the flame's white heart
        image.at(2, 3) = kFire;
        frames.push_back(std::move(image));
    }
    const auto cut = mm6r::assets::framesWithoutFlame(frames, 2.0f);
    REQUIRE(cut.size() == 4);
    for (std::size_t f = 0; f < 4; ++f) {
        // The chain as each frame lit it.
        CHECK(cut[f].at(0, 2).r == frames[f].at(0, 2).r);
        // The flame seen in every frame gone, nothing to fill it from.
        CHECK(cut[f].at(3, 0).a == 0);
        CHECK(cut[f].at(3, 1).a == 0);
        // The embers under the seat kept.
        CHECK(cut[f].at(2, 3) == kFire);
        // Where only flame ever was and no frame shows anything else: empty.
        CHECK(cut[f].at(1, 0).a == 0);
    }
    // The link under the flame from the nearest frame showing it: frame 0
    // from frame 3 (going round), frame 1 from frame 2; frames 2 and 3 their own.
    CHECK(cut[0].at(1, 1) == frames[3].at(1, 1));
    CHECK(cut[1].at(1, 1) == frames[2].at(1, 1));
    CHECK(cut[2].at(1, 1) == frames[2].at(1, 1));
    CHECK(cut[3].at(1, 1) == frames[3].at(1, 1));
    CHECK(mm6r::assets::framesWithoutFlame({}, 2.0f).empty());
}

TEST_CASE("framesWithoutFlame with a glow leaves the flame it cannot fill dim and blurred, behind ours") {
    // 3 x 4, the seat at row 4: a flame at x 1, rows 1..3, in every frame.
    Image image(3, 4);
    for (std::uint32_t y = 1; y < 4; ++y) {
        image.at(1, y) = kFire;
    }
    const std::vector<Image> frames{image, image};
    const auto cut = mm6r::assets::framesWithoutFlame(frames, 4.0f, 0.35f);
    REQUIRE(cut.size() == 2);
    const auto& glow = cut[0].at(1, 2);
    CHECK(glow.a == 255);
    // Dimmer than the flame, and still warm.
    CHECK(glow.r < kFire.r / 2);
    CHECK(glow.r > glow.b);
    // Without a glow, left empty.
    CHECK(mm6r::assets::framesWithoutFlame(frames, 4.0f)[0].at(1, 2).a == 0);
    // The same heat in every frame, where only one frame's flame reached:
    // the flame's changing shape does not show.
    Image lower = image;
    lower.at(1, 1) = {};
    const std::vector<Image> changing{image, lower};
    const auto both = mm6r::assets::framesWithoutFlame(changing, 4.0f, 0.35f);
    CHECK(both[1].at(1, 1) == both[0].at(1, 1));
    CHECK(both[1].at(1, 2) == both[0].at(1, 2));
}

TEST_CASE("framesWithoutFlame takes a tongue torn off over nothing, but not a glint on a chain") {
    // 3 x 12, the seat at row 11: a flame rising from row 10 to row 8 at
    // x 1; in frame 0 a torn tongue at (2, 3) over nothing (empty in frame
    // 1) and a glint at (0, 3) on a chain (the chain there in frame 1).
    Image a(3, 12);
    Image b(3, 12);
    for (std::uint32_t y = 8; y < 11; ++y) {
        a.at(1, y) = kFire;
        b.at(1, y) = kFire;
    }
    a.at(2, 3) = kFire;
    a.at(0, 3) = kFire;
    b.at(0, 3) = kDark;
    const std::vector<Image> frames{a, b};
    const auto cut = mm6r::assets::framesWithoutFlame(frames, 11.0f);
    CHECK(cut[0].at(2, 3).a == 0);
    CHECK(cut[0].at(0, 3) == kFire);
}

TEST_CASE("withoutAbove: everything above a row taken out, the rest as it is") {
    Image image(2, 3);
    for (std::uint32_t y = 0; y < 3; ++y) {
        image.at(0, y) = kFire;
        image.at(1, y) = kDark;
    }
    const auto cut = mm6r::assets::withoutAbove(image, 2);
    CHECK(cut.at(0, 0).a == 0);
    CHECK(cut.at(1, 1).a == 0);
    CHECK(cut.at(0, 2) == kFire);
    CHECK(cut.at(1, 2) == kDark);
}

TEST_CASE("steadyRows: rows of the frames held to their colour on average over the frames") {
    std::vector<Image> frames;
    for (std::uint8_t r : {std::uint8_t{100}, std::uint8_t{200}}) {
        Image image(1, 3);
        for (std::uint32_t y = 0; y < 3; ++y) {
            image.at(0, y) = {.r = r, .g = 50, .b = 10, .a = 255};
        }
        frames.push_back(std::move(image));
    }
    const auto steady = mm6r::assets::steadyRows(frames, 1, 2);
    REQUIRE(steady.size() == 2);
    // Row 1 alike in both, its average; rows 0 and 2 as they were.
    CHECK(steady[0].at(0, 1).r == 150);
    CHECK(steady[1].at(0, 1).r == 150);
    CHECK(steady[0].at(0, 0).r == 100);
    CHECK(steady[1].at(0, 2).r == 200);
}

TEST_CASE("symmetric: a mask made alike on both sides of its middle, by the fuller") {
    Image mask(4, 1);
    mask.at(0, 0) = {.r = 90, .g = 90, .b = 90, .a = 200};
    mask.at(3, 0) = {.r = 40, .g = 40, .b = 40, .a = 50};
    const auto both = mm6r::assets::symmetric(mask, 2.0f);
    CHECK(both.at(3, 0).a == 200);
    CHECK(both.at(0, 0).a == 200);
    CHECK(both.at(3, 0).r == 90);
    CHECK(both.at(1, 0).a == 0);
}

TEST_CASE("meanFlameMask: how often each pixel is flame over the frames, and how bright on average") {
    // 2 x 3, the seat at row 3: a flame at (0, 1) in both frames, at (1, 1)
    // in one only.
    std::vector<Image> frames;
    for (int f = 0; f < 2; ++f) {
        Image image(2, 3);
        image.at(0, 1) = kFire;
        if (f == 0) {
            image.at(1, 1) = kFire;
        }
        frames.push_back(std::move(image));
    }
    const auto mean = mm6r::assets::meanFlameMask(frames, 3.0f);
    REQUIRE(mean.width() == 2);
    REQUIRE(mean.height() == 3);
    CHECK(mean.at(0, 1).a == 255);
    CHECK(mean.at(1, 1).a == 128);
    CHECK(mean.at(0, 1).r == mean.at(1, 1).r);
    CHECK(mean.at(0, 0).a == 0);
    CHECK(mm6r::assets::meanFlameMask({}, 3.0f).empty());
}

TEST_CASE(
    "framesWithoutFlame and meanFlameMask take only the flame grown up from the seat, not a glint apart") {
    // 3 x 12, the seat at row 11: a flame rising from row 10 to row 7 at
    // x 1; a chain's glint in the colours of fire at (1, 2), apart from it.
    Image image(3, 12);
    image.at(1, 2) = kFire;
    for (std::uint32_t y = 7; y < 11; ++y) {
        image.at(1, y) = kFire;
    }
    const std::vector<Image> frames{image, image};
    const auto cut = mm6r::assets::framesWithoutFlame(frames, 11.0f);
    REQUIRE(cut.size() == 2);
    CHECK(cut[0].at(1, 8).a == 0);
    CHECK(cut[0].at(1, 2) == kFire);
    const auto mean = mm6r::assets::meanFlameMask(frames, 11.0f);
    CHECK(mean.at(1, 8).a == 255);
    CHECK(mean.at(1, 2).a == 0);
}

TEST_CASE("meanFlameMask: the flame above the seat by how bright it is, not a chain or the embers under it") {
    // 3 x 3 over 2 frames: a flame at (1, 0) in both, its white heart at
    // (1, 1) in frame 1 only; a chain at (0, 0); embers at (1, 2) under the
    // seat (row 2).
    std::vector<Image> frames;
    for (int f = 0; f < 2; ++f) {
        Image image(3, 3);
        image.at(0, 0) = {.r = 60, .g = 40, .b = 50, .a = 255};
        image.at(1, 0) = kFire;
        if (f == 1) {
            image.at(1, 1) = {.r = 255, .g = 250, .b = 225, .a = 255};
        }
        image.at(1, 2) = kFire;
        frames.push_back(std::move(image));
    }
    const auto mean = mm6r::assets::meanFlameMask(frames, 2.0f);
    REQUIRE(mean.width() == 3);
    REQUIRE(mean.height() == 3);
    CHECK(mean.at(1, 0).a == 255);
    CHECK(mean.at(1, 1).a == 128);
    // How bright: the white heart over the flame's orange.
    CHECK(mean.at(1, 1).r > mean.at(1, 0).r);
    CHECK(mean.at(1, 0).r > 0);
    // Neither the chain nor the embers under the seat.
    CHECK(mean.at(0, 0).a == 0);
    CHECK(mean.at(1, 2).a == 0);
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
    // Each frame kept, its flame above a row cut (the burning rock's), with
    // its top; none, the pictures made steady.
    const auto cut = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 74, "cut": 68}]})", "f");
    REQUIRE(cut.ok());
    CHECK(cut.value()[0].cut == 68.0f);
    CHECK_FALSE(rock.value()[0].cut.has_value());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "cut": 68}]})", "f")
            .ok());
    // A pile's pictures kept frame by frame, not made steady, with its top.
    const auto animated = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 159, "animated": true}]})", "f");
    REQUIRE(animated.ok());
    CHECK(animated.value()[0].animated);
    CHECK_FALSE(rock.value()[0].animated);
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "animated": true}]})", "f")
                    .ok());
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "top": 9, "animated": 1}]})", "f")
                    .ok());
    // How low a pile's flame may go, column by column, with its top.
    const auto floored = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 159, "floor": [[0, 174], [37, 211], [44, 195]]}]})",
        "f");
    REQUIRE(floored.ok());
    REQUIRE(floored.value()[0].floor.size() == 3);
    CHECK(floored.value()[0].floor[1] == std::pair{37.0f, 211.0f});
    CHECK(rock.value()[0].floor.empty());
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "floor": [[0, 1]]}]})", "f")
                    .ok());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(
            R"({"fires": [{"group": "a", "burns": "flame", "top": 9, "floor": [[5, 1], [5, 2]]}]})", "f")
            .ok());
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "top": 9, "floor": [[5]]}]})", "f")
                    .ok());
    // A cup's flame on a dome (the iron torch's knob), on any; none, flat.
    const auto domed =
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "dome": 3}]})", "f");
    REQUIRE(domed.ok());
    CHECK(domed.value()[0].dome == 3.0f);
    CHECK_FALSE(rock.value()[0].dome.has_value());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "dome": -1}]})", "f")
            .ok());
    // A flame in the original's own shape, frame by frame, with its top.
    const auto shaped = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 121, "original": true}]})", "f");
    REQUIRE(shaped.ok());
    CHECK(shaped.value()[0].original);
    CHECK_FALSE(rock.value()[0].original);
    const auto embers = mm6r::assets::parseFireKinds(
        R"({"fires": [{"group": "a", "burns": "flame", "top": 121, "original": true, "embers": 6}]})", "f");
    REQUIRE(embers.ok());
    CHECK(embers.value()[0].embers == 6.0f);
    CHECK_FALSE(shaped.value()[0].embers.has_value());
    CHECK_FALSE(
        mm6r::assets::parseFireKinds(R"({"fires": [{"group": "a", "burns": "flame", "embers": 6}]})", "f")
            .ok());
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "original": true}]})", "f")
                    .ok());
    CHECK_FALSE(mm6r::assets::parseFireKinds(
                    R"({"fires": [{"group": "a", "burns": "flame", "top": 9, "original": 1}]})", "f")
                    .ok());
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

TEST_CASE("parseObjectLights reads a burning rock: its tail, its trail's fire and its burst's flash") {
    const auto lights = mm6r::assets::parseObjectLights(
        R"({"objects": [{"object": 1080, "light": 540, "ball": true, "rock": true, "tail": 2.5, "trailFire": 0.6},
                        {"object": 1081, "light": 2040, "burstOf": 1080, "grow": 3, "flash": true}]})",
        "fires.json");
    REQUIRE(lights.ok());
    REQUIRE(lights.value().size() == 2);
    CHECK(lights.value()[0].rock);
    CHECK(lights.value()[0].tail == 2.5f);
    CHECK(lights.value()[0].trailFire == 0.6f);
    CHECK_FALSE(lights.value()[0].flash);
    CHECK(lights.value()[1].flash);
    CHECK_FALSE(lights.value()[1].rock);
    // A ball by default: no rock, no tail, its smoke burning a third of its life.
    const auto plain =
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "ball": true}]})", "f");
    REQUIRE(plain.ok());
    CHECK_FALSE(plain.value()[0].rock);
    CHECK(plain.value()[0].tail == 0.0f);
    CHECK(plain.value()[0].trailFire == doctest::Approx(1.0f / 3.0f));
    // A rock only as a ball, a tail only with a ball, the trail's fire within
    // 0 to 1, a flash only with burstOf.
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "rock": true}]})", "f")
            .ok());
    CHECK_FALSE(mm6r::assets::parseObjectLights(
                    R"({"objects": [{"object": 1, "light": 9, "burstOf": 2, "tail": 2}]})", "f")
                    .ok());
    CHECK_FALSE(mm6r::assets::parseObjectLights(
                    R"({"objects": [{"object": 1, "light": 9, "ball": true, "trailFire": 1.5}]})", "f")
                    .ok());
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "flash": true}]})", "f")
            .ok());
}

TEST_CASE("parseObjectLights reads a ball's or a burst's size against the original's picture") {
    const auto lights = mm6r::assets::parseObjectLights(
        R"({"objects": [{"object": 1080, "light": 540, "ball": true, "size": 2},
                        {"object": 1081, "light": 2040, "burstOf": 1080, "size": 1.5},
                        {"object": 1050, "light": 900, "ball": true}]})",
        "fires.json");
    REQUIRE(lights.ok());
    REQUIRE(lights.value().size() == 3);
    CHECK(lights.value()[0].size == 2.0f);
    CHECK(lights.value()[1].size == 1.5f);
    CHECK(lights.value()[2].size == 1.0f);
    // Over 0, and only for a ball or its burst.
    CHECK_FALSE(mm6r::assets::parseObjectLights(
                    R"({"objects": [{"object": 1, "light": 9, "ball": true, "size": 0}]})", "f")
                    .ok());
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "size": 2}]})", "f").ok());
}

TEST_CASE("parseObjectLights reads a fire that engulfs its target and how long it burns") {
    const auto lights = mm6r::assets::parseObjectLights(
        R"({"objects": [{"object": 1091, "light": 900, "engulf": true, "life": 3.5},
                        {"object": 1051, "light": 900, "burstOf": 1050}]})",
        "fires.json");
    REQUIRE(lights.ok());
    REQUIRE(lights.value().size() == 2);
    CHECK(lights.value()[0].engulf);
    CHECK(lights.value()[0].life == 3.5f);
    CHECK_FALSE(lights.value()[1].engulf);
    // Its life only with engulf, over 0; engulf not with a ball or a burst
    // of one (it takes its size from its target).
    CHECK_FALSE(mm6r::assets::parseObjectLights(
                    R"({"objects": [{"object": 1, "light": 9, "engulf": true, "life": 0}]})", "f")
                    .ok());
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "life": 2}]})", "f").ok());
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(
            R"({"objects": [{"object": 1, "light": 9, "ball": true, "engulf": true, "life": 2}]})", "f")
            .ok());
    CHECK_FALSE(
        mm6r::assets::parseObjectLights(R"({"objects": [{"object": 1, "light": 9, "engulf": true}]})", "f")
            .ok());
}

TEST_CASE("parseObjectLights reads a flame torn back without a rock and a burst rising as a bush of flame") {
    const auto lights = mm6r::assets::parseObjectLights(
        R"({"objects": [{"object": 1030, "light": 680, "ball": true, "tail": 1},
                        {"object": 1031, "light": 450, "burstOf": 1030, "grow": 2, "rise": true}]})",
        "fires.json");
    REQUIRE(lights.ok());
    REQUIRE(lights.value().size() == 2);
    CHECK_FALSE(lights.value()[0].rock);
    CHECK(lights.value()[0].tail == 1.0f);
    CHECK_FALSE(lights.value()[0].rise);
    CHECK(lights.value()[1].rise);
    // Rising only for a burst.
    CHECK_FALSE(mm6r::assets::parseObjectLights(
                    R"({"objects": [{"object": 1, "light": 9, "ball": true, "rise": true}]})", "f")
                    .ok());
    CHECK_FALSE(mm6r::assets::parseObjectLights(
                    R"({"objects": [{"object": 1, "light": 9, "burstOf": 2, "rise": 1}]})", "f")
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
