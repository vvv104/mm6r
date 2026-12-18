#include "mm6r/rules/music.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <ostream>
#include <string>

using mm6r::rules::mapTrack;
using mm6r::rules::parseMusicRules;

namespace {

const char* kMusic = R"({"music": {"groups": [[2, 3], [7, 3], [14, 2]], "night": {"track": 13, "after": 20},
    "title": {"track": 13, "from": 18.5}, "story": 10}})";

} // namespace

TEST_CASE("musicNight: outdoors after its hour") {
    mm6r::rules::MusicRules rules;
    rules.nightTrack = 13;
    rules.nightAfter = 20;
    CHECK(mm6r::rules::musicNight(rules, true, 21));
    CHECK_FALSE(mm6r::rules::musicNight(rules, true, 20));
    CHECK_FALSE(mm6r::rules::musicNight(rules, true, 3));
    CHECK_FALSE(mm6r::rules::musicNight(rules, false, 22));
    rules.nightTrack = 0;
    CHECK_FALSE(mm6r::rules::musicNight(rules, true, 22));
}

TEST_CASE("parseMusicRules reads the groups, the night's track, the title's and the story's") {
    const auto rules = parseMusicRules(kMusic, "test.json");
    REQUIRE(rules.ok());
    CHECK(rules.value().groups.at(2) == 3);
    CHECK(rules.value().groups.at(14) == 2);
    CHECK(rules.value().nightTrack == 13);
    CHECK(rules.value().nightAfter == 20);
    CHECK(rules.value().titleTrack == 13);
    CHECK(rules.value().titleFrom == doctest::Approx(18.5));
    CHECK(rules.value().storyTrack == 10);
    CHECK_FALSE(parseMusicRules(R"({"music": {"groups": [[2, 0]]}})", "bad.json").ok());
    CHECK_FALSE(parseMusicRules(R"({"other": 1})", "none.json").ok());
}

TEST_CASE("a map plays its track, one of its group, or at night outdoors the night's") {
    const auto rules = parseMusicRules(kMusic, "test.json").value();
    const auto pick = [](std::size_t value) { return [value](std::size_t count) { return value % count; }; };
    CHECK(mapTrack(rules, 5, true, 12, pick(0)) == 5);
    CHECK(mapTrack(rules, 0, false, 12, pick(0)) == 0);
    CHECK(mapTrack(rules, 2, true, 12, pick(0)) == 2);
    CHECK(mapTrack(rules, 2, true, 12, pick(2)) == 4);
    CHECK(mapTrack(rules, 7, false, 12, pick(1)) == 8);
    CHECK(mapTrack(rules, 14, true, 12, pick(1)) == 15);
    CHECK(mapTrack(rules, 14, true, 12, pick(2)) == 14);
    // After the 20th hour outdoors the night's, whatever the map's.
    CHECK(mapTrack(rules, 5, true, 21, pick(0)) == 13);
    CHECK(mapTrack(rules, 0, true, 23, pick(0)) == 13);
    CHECK(mapTrack(rules, 5, true, 20, pick(0)) == 5);
    CHECK(mapTrack(rules, 5, true, 3, pick(0)) == 5);
    CHECK(mapTrack(rules, 5, false, 22, pick(0)) == 5); // indoors
}
