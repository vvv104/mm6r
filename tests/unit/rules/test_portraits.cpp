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

TEST_CASE("portraits: the faces of the look up and down and of the yell, read from the exe") {
    const auto rules = portraitRules();
    CHECK(rules.lookUpFace > 0);
    CHECK(rules.lookDownFace > 0);
    CHECK(rules.yellFace > 0);
    CHECK(rules.learnSpellFace > 0);
    CHECK(rules.readScrollFace > 0);
    CHECK(rules.lackSkillFace > 0);
    CHECK_FALSE(rules.depositFaces.empty());
    CHECK(rules.lookUpFace != rules.lookDownFace);
    CHECK(rules.hitFaces == std::vector<int>{37, 38});
    CHECK(rules.missFaces == std::vector<int>{48, 49, 50});
    CHECK(rules.killWeakFaces == std::vector<int>{37, 38, 45});
    CHECK(rules.killStrongFaces == std::vector<int>{47, 53});
    CHECK(rules.killPercent == 20);
    CHECK(rules.strongHitPoints == 100);
}
