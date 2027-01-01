#include "mm6r/rules/movement.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <numbers>
#include <ostream>
#include <string>

using mm6r::rules::loadMovement;
using mm6r::rules::parseMovement;

TEST_CASE("parseMovement reads the movement of a rules file") {
    const auto movement = parseMovement(R"({"profile": "test", "movement": {
        "speed": 700, "runFactor": 2, "backFactor": 1, "strafeFactor": 0.5, "turnRateDegrees": 90, "eyeHeight": 150,
        "gravity": 1000, "jumpSpeed": 400, "radius": 30, "height": 180, "stepHeight": 20, "ceilingGive": 31,
        "steepRise": 512, "reach": 300, "fallHeight": 512, "fallDamagePercent": 10, "steepestClimbDegrees": 60,
        "runsAllWays": true, "followsSlopesDown": false}})",
                                        "test.json");
    REQUIRE(movement.ok());
    CHECK(movement.value().speed == doctest::Approx(700.0f));
    CHECK(movement.value().turnRate == doctest::Approx(std::numbers::pi_v<float> / 2.0f));
    CHECK(movement.value().eyeHeight == doctest::Approx(150.0f));
    CHECK(movement.value().gravity == doctest::Approx(1000.0f));
    CHECK(movement.value().jumpSpeed == doctest::Approx(400.0f));
    CHECK(movement.value().radius == doctest::Approx(30.0f));
    CHECK(movement.value().height == doctest::Approx(180.0f));
    CHECK(movement.value().stepHeight == doctest::Approx(20.0f));
    CHECK(movement.value().ceilingGive == doctest::Approx(31.0f));
    CHECK(movement.value().steepRise == doctest::Approx(512.0f));
    CHECK(movement.value().runFactor == doctest::Approx(2.0f));
    CHECK(movement.value().steepestClimb == doctest::Approx(std::numbers::pi_v<float> / 3.0f));
    CHECK(movement.value().runsAllWays);
    CHECK_FALSE(movement.value().followsSlopesDown);
    CHECK(movement.value().reach == doctest::Approx(300.0f));
    CHECK(movement.value().lookStep == doctest::Approx(0.0f));     // none in the file
    CHECK(movement.value().flyRunFactor == doctest::Approx(0.0f)); // no flight
    CHECK(movement.value().indoorLift == doctest::Approx(0.0f));   // none in the file
}

TEST_CASE("parseMovement reads how far above an indoor floor the party stands") {
    const auto movement = parseMovement(R"({"movement": {
        "speed": 700, "runFactor": 2, "backFactor": 1, "strafeFactor": 0.5, "turnRateDegrees": 90, "eyeHeight": 150,
        "gravity": 1000, "jumpSpeed": 400, "radius": 30, "height": 180, "stepHeight": 20, "ceilingGive": 31,
        "steepRise": 512, "reach": 300, "fallHeight": 512, "fallDamagePercent": 10, "steepestClimbDegrees": 60,
        "runsAllWays": true, "followsSlopesDown": false, "indoorLift": 1}})",
                                        "test.json");
    REQUIRE(movement.ok());
    CHECK(movement.value().indoorLift == doctest::Approx(1.0f));
    CHECK_FALSE(parseMovement(R"({"movement": {
        "speed": 700, "runFactor": 2, "backFactor": 1, "strafeFactor": 0.5, "turnRateDegrees": 90, "eyeHeight": 150,
        "gravity": 1000, "jumpSpeed": 400, "radius": 30, "height": 180, "stepHeight": 20, "ceilingGive": 31,
        "steepRise": 512, "reach": 300, "fallHeight": 512, "fallDamagePercent": 10, "steepestClimbDegrees": 60,
        "runsAllWays": true, "followsSlopesDown": false, "indoorLift": -1}})",
                              "test.json")
                    .ok());
}

TEST_CASE(
    "parseMovement reads the exe's indoor fall: anew each of its frames under a height; fallHeightIndoors") {
    const char* common = R"("speed": 700, "runFactor": 2, "backFactor": 1, "strafeFactor": 0.5,
        "turnRateDegrees": 90, "eyeHeight": 150, "gravity": 640, "jumpSpeed": 400, "radius": 30, "height": 180,
        "stepHeight": 20, "ceilingGive": 31, "steepRise": 512, "reach": 300, "fallHeight": 512,
        "fallDamagePercent": 10, "steepestClimbDegrees": 60, "runsAllWays": true, "followsSlopesDown": false)";
    const auto movement = parseMovement(std::string(R"({"movement": {)") + common +
                                            R"(, "indoorFallFrames": 64, "indoorFallAnew": 33}})",
                                        "a.json");
    REQUIRE(movement.ok());
    CHECK(movement.value().indoorFallFrames == doctest::Approx(64.0f));
    CHECK(movement.value().indoorFallAnew == doctest::Approx(33.0f));
    // A fall hurts indoors only if its last frame begins 33 or more over the
    // floor: falling faster than 33 a frame, from (33 * 64)^2 / (2 * 640).
    CHECK(mm6r::rules::fallHeightIndoors(movement.value()) == doctest::Approx(2112.0f * 2112.0f / 1280.0f));
    // None in the file: as outdoors.
    const auto plain = parseMovement(std::string(R"({"movement": {)") + common + "}}", "a.json");
    REQUIRE(plain.ok());
    CHECK(mm6r::rules::fallHeightIndoors(plain.value()) == doctest::Approx(512.0f));
    // Only both together.
    CHECK_FALSE(
        parseMovement(std::string(R"({"movement": {)") + common + R"(, "indoorFallFrames": 64}})", "a.json")
            .ok());
}

TEST_CASE("parseMovement reads the speed and the ceiling of flight, together") {
    const char* common = R"("speed": 700, "runFactor": 2, "backFactor": 1, "strafeFactor": 0.5,
        "turnRateDegrees": 90, "eyeHeight": 150, "gravity": 1000, "jumpSpeed": 400, "radius": 30, "height": 180,
        "stepHeight": 20, "ceilingGive": 31, "steepRise": 512, "reach": 300, "fallHeight": 512,
        "fallDamagePercent": 10, "steepestClimbDegrees": 60, "runsAllWays": true, "followsSlopesDown": false)";
    const auto both = parseMovement(
        std::string(R"({"movement": {)") + common + R"(, "flyCeiling": 3000, "flyRunFactor": 4}})", "a.json");
    REQUIRE(both.ok());
    CHECK(both.value().flyCeiling == doctest::Approx(3000.0f));
    CHECK(both.value().flyRunFactor == doctest::Approx(4.0f));
    CHECK(both.value().freeLookMost == doctest::Approx(0.0f)); // none: the camera's own
    const auto look = parseMovement(
        std::string(R"({"movement": {)") + common + R"(, "freeLookMostDegrees": 60}})", "c.json");
    REQUIRE(look.ok());
    CHECK(look.value().freeLookMost == doctest::Approx(std::numbers::pi_v<float> / 3.0f));
    CHECK_FALSE(parseMovement(std::string(R"({"movement": {)") + common + R"(, "freeLookMostDegrees": 90}})",
                              "d.json")
                    .ok());
    const auto one =
        parseMovement(std::string(R"({"movement": {)") + common + R"(, "flyRunFactor": 4}})", "b.json");
    REQUIRE_FALSE(one.ok());
    CHECK(one.error().context == "b.json: movement");
}

TEST_CASE("parseMovement names what is wrong") {
    const auto broken = parseMovement("{", "a.json");
    REQUIRE_FALSE(broken.ok());
    CHECK(broken.error().context == "a.json");

    const auto missing = parseMovement(R"({"movement": {"speed": 700}})", "b.json");
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().context == "b.json: movement.runFactor");

    const auto negative = parseMovement(R"({"movement": {"speed": -1, "turnRateDegrees": 90,
        "eyeHeight": 150, "gravity": 1000, "jumpSpeed": 400}})",
                                        "c.json");
    REQUIRE_FALSE(negative.ok());
    CHECK(negative.error().context == "c.json: movement.speed");

    const auto text = parseMovement(R"({"movement": {"speed": "fast", "turnRateDegrees": 90,
        "eyeHeight": 150, "gravity": 1000, "jumpSpeed": 400}})",
                                    "d.json");
    REQUIRE_FALSE(text.ok());

    CHECK_FALSE(parseMovement(R"({"profile": "mm6"})", "e.json").ok());
    CHECK_FALSE(loadMovement("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the movement of the party") {
    const auto movement = loadMovement(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(movement.ok());
    CHECK(movement.value().eyeHeight == doctest::Approx(160.0f));
    // The keys tilt the view a step of 25 and at most 128 of 2048 to a turn (the exe's).
    CHECK(movement.value().lookStep == doctest::Approx(25.0f * 2.0f * 3.14159265f / 2048.0f));
    CHECK(movement.value().lookMost == doctest::Approx(128.0f * 2.0f * 3.14159265f / 2048.0f));
}

TEST_CASE("movement: in flight the party sways 4 up and down every 2048 ms of real time, as the exe") {
    const auto movement = mm6r::rules::loadMovement(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(movement.ok());
    CHECK(mm6r::rules::flySway(movement.value(), 0.0) == doctest::Approx(4.0f));
    CHECK(mm6r::rules::flySway(movement.value(), 512.0) == doctest::Approx(0.0f).epsilon(0.001));
    CHECK(mm6r::rules::flySway(movement.value(), 1024.0) == doctest::Approx(-4.0f));
    CHECK(mm6r::rules::flySway(movement.value(), 2048.0 + 1024.0) == doctest::Approx(-4.0f));
    CHECK(mm6r::rules::flySway(mm6r::rules::Movement{}, 1024.0) == doctest::Approx(0.0f));
}
