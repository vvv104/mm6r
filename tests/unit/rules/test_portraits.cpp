#include "mm6r/rules/portraits.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::FaceState;

namespace {

mm6r::rules::PortraitRules portraitRules() {
    return mm6r::rules::loadPortraitRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
}

int lengthOf(int expression) {
    return expression == 13 ? 2 : 8;
}

} // namespace

TEST_CASE("stepFace: neutral for a while, then now and then an idle face; a condition's face shows, read "
          "from the exe") {
    const auto rules = portraitRules();
    CHECK(rules.conditions.at("asleep") == 4);
    CHECK(rules.pictures.at("dead") == "DEAD");
    std::mt19937 random(5);
    FaceState face;
    int idles = 0;
    for (int i = 0; i < 2000; ++i) {
        mm6r::rules::stepFace(rules, face, std::nullopt, 16, lengthOf, random);
        CHECK(face.duration <= 32 + 256);
        idles += face.expression != rules.neutral ? 1 : 0;
    }
    CHECK(idles > 0);
    mm6r::rules::stepFace(rules, face, 4, 16, lengthOf, random);
    CHECK(face.expression == 4);
}

TEST_CASE("reactFace: a hurt face over all but the held ones; it runs out before a condition's face") {
    const auto rules = portraitRules();
    std::mt19937 random(1);
    FaceState face;
    CHECK(mm6r::rules::reactFace(rules, face, 35, lengthOf));
    CHECK(face.expression == 35);
    CHECK(face.duration == 64);
    mm6r::rules::stepFace(rules, face, 4, 16, lengthOf, random); // asleep, but hurt first
    CHECK(face.expression == 35);
    mm6r::rules::stepFace(rules, face, 4, 64, lengthOf, random);
    CHECK(face.expression == 4);
    CHECK(mm6r::rules::reactFace(rules, face, 34, lengthOf)); // hurt replaces asleep
    face = {.expression = 12, .elapsed = 0, .duration = 0};   // stoned holds
    CHECK_FALSE(mm6r::rules::reactFace(rules, face, 34, lengthOf));
    face = {.expression = 4, .elapsed = 0, .duration = 0};
    CHECK_FALSE(mm6r::rules::reactFace(rules, face, 25, lengthOf)); // only hurt over asleep
}

TEST_CASE("portraits: the sparks events show over faces, read from the exe") {
    const auto rules = portraitRules();
    REQUIRE(rules.eventSparks.contains(16)); // a quest bit, by every change
    CHECK(rules.eventSparks.at(16).set == "over01");
    CHECK(rules.eventSparks.at(16).add == "over01");
    CHECK(rules.eventSparks.at(16).subtract == "over01");
    CHECK(rules.eventSparks.at(213).set == "over01");
    // A range: every bonus and base value of 25 to 55.
    CHECK(rules.eventSparks.at(28).set == "over02");
    CHECK(rules.eventSparks.at(55).subtract == "over02");
    CHECK(rules.eventSparks.at(36).add == "over03");
    // Some by one change only, or by another group.
    CHECK(rules.eventSparks.at(5).set == "over01");
    CHECK(rules.eventSparks.at(5).add == "over02");
    CHECK(rules.eventSparks.at(23).add.empty());       // food added: none
    CHECK(rules.eventSparks.at(104).subtract.empty()); // conditions cured by Subtract: none
    CHECK_FALSE(rules.eventSparks.contains(84));       // not a skill
    CHECK_FALSE(rules.eventSparks.contains(205));      // an auto note: none
}

TEST_CASE("portraits: the faces of the look up and down and of the yell, read from the exe") {
    const auto rules = portraitRules();
    const auto faces = [&rules](int number) {
        const auto* reaction = mm6r::rules::reactionOf(rules, number);
        REQUIRE(reaction != nullptr);
        return reaction->faces;
    };
    const auto r = [&rules](std::string_view name) { return mm6r::rules::reactionNamed(rules, name); };
    CHECK(rules.table.size() == 103);
    CHECK(r("none of these") == 0);
    CHECK(faces(r("lookUp")) == std::vector<int>{31});
    CHECK(faces(r("lookDown")) == std::vector<int>{32});
    CHECK(faces(r("yell")) == std::vector<int>{46});
    CHECK(faces(r("learnSpell")) == std::vector<int>{27});
    CHECK(faces(r("readScroll")) == std::vector<int>{49});
    CHECK(faces(r("lackSkill")) == std::vector<int>{25});
    CHECK(faces(r("deposit")) == std::vector<int>{48, 49});
    CHECK(faces(r("hurt")) == rules.hurt);
    CHECK(faces(r("hit")) == std::vector<int>{37, 38});
    CHECK(faces(r("miss")) == std::vector<int>{48, 49, 50});
    CHECK(faces(r("killWeak")) == std::vector<int>{37, 38, 45});
    CHECK(faces(r("killStrong")) == std::vector<int>{47, 53});
    // A talk with an NPC opening: one greeting, another with a reputation below 0.
    CHECK(mm6r::rules::greetReaction(rules, 0) == 22);
    CHECK(mm6r::rules::greetReaction(rules, 5) == 22);
    CHECK(mm6r::rules::greetReaction(rules, -1) == 23);
    CHECK(mm6r::rules::reactionOf(rules, 22) != nullptr);
    CHECK(mm6r::rules::reactionOf(rules, 23) != nullptr);
    // Hurt, a character says one of two kinds; a miss says nothing.
    CHECK(mm6r::rules::reactionOf(rules, r("hurt"))->speech == std::vector<int>{34, 35});
    CHECK(mm6r::rules::reactionOf(rules, r("miss"))->speech.empty());
    CHECK(mm6r::rules::reactionOf(rules, 0) == nullptr);
    CHECK(mm6r::rules::reactionOf(rules, 103) == nullptr);
    CHECK(rules.killPercent == 20);
    CHECK(rules.strongHitPoints == 100);
    CHECK(rules.valuableItem == 1000);
    // The numbers beside the reactions are no reactions; each reaction named
    // is one of the table.
    CHECK(rules.fallSpeed > 0);
    CHECK(rules.houseFirst > 0);
    CHECK(rules.houseLast > rules.houseFirst);
    CHECK(r("fallSpeed") == 0);
    CHECK(r("houseFirst") == 0);
    for (const auto* name :
         {"begged", "begRefused", "threatened", "threatRefused", "bribeRefused", "falling", "enterHouse",
          "revived", "leaveInDanger", "shoot", "tip", "weakened", "noSpellSkill"}) {
        CAPTURE(name);
        CHECK(mm6r::rules::reactionOf(rules, r(name)) != nullptr);
    }
}
