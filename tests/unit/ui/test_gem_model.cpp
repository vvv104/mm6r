#include "mm6r/ui/gem_model.h"

#include <doctest/doctest.h>

#include <cmath>
#include <string>

using mm6r::ui::absorption;
using mm6r::ui::parseGemModel;

namespace {

// A cube two units across, of one material.
const std::string kCube = R"({
    "extent": [4, 4],
    "faces": [[1, 0, 0, 1], [-1, 0, 0, 1], [0, 1, 0, 1], [0, -1, 0, 1], [0, 0, 1, 1], [0, 0, -1, 1]],
    "thickness": 30,
    "glow": 0.25,
    "materials": {"emerald": {"colour": [0.1, 0.8, 0.4], "refraction": 1.58}}
})";

} // namespace

TEST_CASE("parseGemModel reads the faces, the extent and the materials of a stone") {
    const auto model = parseGemModel(kCube, "cube.json");
    REQUIRE(model);
    CHECK(model.value().extent.x == doctest::Approx(4.0f));
    REQUIRE(model.value().faces.size() == 6);
    CHECK(model.value().faces[4].z == doctest::Approx(1.0f));
    CHECK(model.value().faces[4].w == doctest::Approx(1.0f));
    CHECK(model.value().thickness == doctest::Approx(30.0f));
    CHECK(model.value().glow == doctest::Approx(0.25f));
    const auto found = model.value().materials.find("emerald");
    REQUIRE(found != model.value().materials.end());
    CHECK(found->second.colour.y == doctest::Approx(0.8f));
    CHECK(found->second.refraction == doctest::Approx(1.58f));
}

TEST_CASE("parseGemModel refuses what cannot be drawn") {
    CHECK_FALSE(parseGemModel("{", "broken.json"));
    // A normal not of length 1.
    CHECK_FALSE(parseGemModel(R"({"extent": [4, 4], "faces": [[2, 0, 0, 1], [-1, 0, 0, 1], [0, 1, 0, 1],
                                  [0, -1, 0, 1]], "thickness": 1, "glow": 0, "materials": {}})",
                              "long.json"));
    // Light taken away by a glow below 0.
    CHECK_FALSE(parseGemModel(R"({"extent": [4, 4], "faces": [[1, 0, 0, 1], [-1, 0, 0, 1], [0, 1, 0, 1],
                                  [0, -1, 0, 1]], "thickness": 1, "glow": -1, "materials": {}})",
                              "dark.json"));
    // Fewer than four faces close nothing.
    CHECK_FALSE(parseGemModel(
        R"({"extent": [4, 4], "faces": [[1, 0, 0, 1]], "thickness": 1, "glow": 0, "materials": {}})",
        "open.json"));
    // Light bent less than in air.
    CHECK_FALSE(parseGemModel(R"({"extent": [4, 4], "faces": [[1, 0, 0, 1], [-1, 0, 0, 1], [0, 1, 0, 1],
                                  [0, -1, 0, 1]], "thickness": 1, "glow": 0,
                                  "materials": {"odd": {"colour": [1, 1, 1], "refraction": 0.5}}})",
                              "odd.json"));
    // A colour that lets nothing through.
    CHECK_FALSE(parseGemModel(R"({"extent": [4, 4], "faces": [[1, 0, 0, 1], [-1, 0, 0, 1], [0, 1, 0, 1],
                                  [0, -1, 0, 1]], "thickness": 1, "glow": 0,
                                  "materials": {"black": {"colour": [0, 1, 1], "refraction": 1.5}}})",
                              "black.json"));
}

TEST_CASE("absorption lets a material's colour through a stone of the model's thickness") {
    const auto model = parseGemModel(kCube, "cube.json").value();
    const auto taken = absorption(model, model.materials.at("emerald"));
    CHECK(std::exp(-taken.x * 30.0f) == doctest::Approx(0.1f));
    CHECK(std::exp(-taken.y * 30.0f) == doctest::Approx(0.8f));
    CHECK(std::exp(-taken.z * 30.0f) == doctest::Approx(0.4f));
}

TEST_CASE("glow is the model's share of a material's colour") {
    const auto model = parseGemModel(kCube, "cube.json").value();
    const auto light = mm6r::ui::glow(model, model.materials.at("emerald"));
    CHECK(light.x == doctest::Approx(0.025f));
    CHECK(light.y == doctest::Approx(0.2f));
    CHECK(light.z == doctest::Approx(0.1f));
}
