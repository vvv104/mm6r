#include "mm6r/app/monster_motion.h"

#include <doctest/doctest.h>

#include <ostream>
#include <random>

using mm6r::app::MonsterMotion;
using mm6r::data::MonsterPose;

namespace {

mm6r::rules::MonsterCardRules rules(int attackPercent) {
    mm6r::rules::MonsterCardRules out;
    out.firstFidget = 100;
    out.firstFidgetSpread = 1;
    out.stand = 50;
    out.standSpread = 1;
    out.attackPercent = attackPercent;
    return out;
}

} // namespace

TEST_CASE("a monster's card fidgets first, then stands, then fidgets or attacks for its animation") {
    std::mt19937 random(7);
    MonsterMotion motion(rules(0));
    const MonsterMotion::Length length = [](MonsterPose pose) {
        return pose == MonsterPose::Fidget ? 30 : 40;
    };
    motion.show(5, random);
    CHECK(motion.pose() == MonsterPose::Fidget);
    motion.advance(100, length, random);
    CHECK(motion.pose() == MonsterPose::Fidget);
    CHECK(motion.ticks() == 100);
    motion.advance(1, length, random);
    CHECK(motion.pose() == MonsterPose::Standing);
    CHECK(motion.ticks() == 0);
    motion.advance(51, length, random);
    CHECK(motion.pose() == MonsterPose::Fidget); // never attacks at 0 in a hundred
    motion.advance(31, length, random);
    CHECK(motion.pose() == MonsterPose::Standing);
}

TEST_CASE("a monster's card attacks as often as the rules say, and begins anew for another kind") {
    std::mt19937 random(7);
    MonsterMotion motion(rules(100));
    const MonsterMotion::Length length = [](MonsterPose) { return 40; };
    motion.show(5, random);
    motion.advance(101, length, random);
    motion.advance(51, length, random);
    CHECK(motion.pose() == MonsterPose::MeleeAttack);
    // The same kind goes on; another begins with a fidget.
    motion.show(5, random);
    CHECK(motion.pose() == MonsterPose::MeleeAttack);
    motion.show(6, random);
    CHECK(motion.pose() == MonsterPose::Fidget);
    CHECK(motion.ticks() == 0);
}
