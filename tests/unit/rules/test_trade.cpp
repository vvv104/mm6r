// Prices measured in the original's shops, guild, hall and teachers of New
// Sorpigal (08): a weapon shop and a guild of multiplier 1.5, a general store
// of 2, a hall of 10.
#include "mm6r/rules/trade.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

using mm6r::rules::Mastery;
using mm6r::rules::TradeRules;

namespace {

TradeRules mm6Trade() {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    auto rules = mm6r::rules::parseTradeRules(text.str(), "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

} // namespace

TEST_CASE("trade: the Merchant discount grows with level and mastery") {
    const auto rules = mm6Trade();
    CHECK(merchantDiscount(rules, {.level = 0, .mastery = Mastery::None}) == 0);
    CHECK(merchantDiscount(rules, {.level = 1, .mastery = Mastery::Basic}) == 10);
    CHECK(merchantDiscount(rules, {.level = 4, .mastery = Mastery::Basic}) == 19);
    CHECK(merchantDiscount(rules, {.level = 3, .mastery = Mastery::Expert}) == 19);
    CHECK(merchantDiscount(rules, {.level = 4, .mastery = Mastery::Master}) == 27);
}

TEST_CASE("trade: hired traders add to the Merchant skill of everyone, read from the exe") {
    const auto rules = mm6Trade();
    // A Trader (npcprof.txt 20) adds 4: without the skill, 4 levels at the factor of Basic.
    const std::vector<std::uint32_t> trader{20};
    CHECK(merchantDiscount(rules, {.level = 0, .mastery = Mastery::None}, trader) == 19);
    // A Trader and a Duper (50, 8) with Expert 3: 15 levels.
    const std::vector<std::uint32_t> both{20, 50};
    CHECK(merchantDiscount(rules, {.level = 3, .mastery = Mastery::Expert}, both) == 67);
    // Two of the same profession count once; others add nothing.
    const std::vector<std::uint32_t> twice{20, 20, 1};
    CHECK(merchantDiscount(rules, {.level = 1, .mastery = Mastery::Basic}, twice) == 22);
}

TEST_CASE("trade: a shop asks value × multiplier less the discount, not below the value") {
    CHECK(mm6r::rules::buyPrice(50, 1.5, 0) == 75);
    CHECK(mm6r::rules::buyPrice(15, 1.5, 0) == 22);
    CHECK(mm6r::rules::buyPrice(290, 1.5, 0) == 435);
    CHECK(mm6r::rules::buyPrice(290, 1.5, 19) == 352);
    CHECK(mm6r::rules::buyPrice(15, 1.5, 19) == 17);
    CHECK(mm6r::rules::buyPrice(290, 1.5, 23) == 334);
    CHECK(mm6r::rules::buyPrice(40, 1.5, 13) == 52);
    CHECK(mm6r::rules::buyPrice(290, 1.5, 27) == 317);
    CHECK(mm6r::rules::buyPrice(290, 1.5, 37) == 290); // the value at least
    CHECK(mm6r::rules::buyPrice(200, 1.5, 0) == 300);  // a spellbook in the guild
}

TEST_CASE("trade: a shop pays less than a general store's half") {
    const auto rules = mm6Trade();
    CHECK(salePrice(rules, 290, 1.5, 0, false) == 82);
    CHECK(salePrice(rules, 120, 1.5, 0, false) == 34);
    CHECK(salePrice(rules, 290, 1.5, 19, false) == 137);
    CHECK(salePrice(rules, 100, 1.5, 19, false) == 47);
    CHECK(salePrice(rules, 8, 1.5, 19, false) == 3);
    CHECK(salePrice(rules, 200, 2.0, 0, true) == 25);
    CHECK(salePrice(rules, 5, 2.0, 0, true) == 1); // at least 1
    // Measured at The Common Defense (1.5): Steel Chain Mail, Leather Armor, Helm.
    CHECK(repairPrice(rules, 600, 1.5, 0) == 133);
    CHECK(repairPrice(rules, 150, 1.5, 0) == 33);
    CHECK(repairPrice(rules, 60, 1.5, 0) == 13);
    CHECK(salePrice(rules, 200, 2.0, 19, true) == 44);
    CHECK(salePrice(rules, 300, 2.0, 19, true) == 66);
    CHECK(salePrice(rules, 200, 2.0, 57, true) == 82);
    // A Witch Ring (700) with a standard bonus of strength 2.
    CHECK(salePrice(rules, itemValue(rules, 700, 2), 2.0, 0, true) == 112);
    CHECK(salePrice(rules, itemValue(rules, 700, 2), 2.0, 27, true) == 234);
}

TEST_CASE("trade: training costs level × multiplier less the discount") {
    const auto rules = mm6Trade();
    CHECK(mm6r::rules::trainingCost(rules, 0, 1, 10.0, 0) == 10);
    CHECK(mm6r::rules::trainingCost(rules, 0, 14, 10.0, 0) == 140);
    CHECK(mm6r::rules::trainingCost(rules, 0, 10, 10.0, 19) == 81);
    CHECK(mm6r::rules::trainingCost(rules, 0, 10, 10.0, 57) == 43);
    CHECK(experienceToTrain(rules, 2) == 3000);
    CHECK(experienceToTrain(rules, 5) == 15000);
    CHECK(experienceToTrain(rules, 10) == 55000);
    CHECK(skillPointsForLevel(rules, 2) == 5);
    CHECK(skillPointsForLevel(rules, 10) == 6);
    CHECK(skillPointsForLevel(rules, 15) == 6);
}

TEST_CASE("trade: a hall trains with the experience, up to its maximum") {
    const auto rules = mm6Trade();
    CHECK(mm6r::rules::hallMaximumLevel("Max level = 15") == 15);
    CHECK(mm6r::rules::hallMaximumLevel("Max Level =100") == 100);
    CHECK_FALSE(mm6r::rules::hallMaximumLevel("No Max").has_value());
    mm6r::rules::Character c;
    c.level = 2;
    c.experience = 290; // measured: "You need 2710 more experience to train to level 3"
    auto offer = trainingOffer(rules, c, 10.0, 15, 0);
    CHECK(offer.kind == mm6r::rules::TrainingOffer::Kind::NeedExperience);
    CHECK(offer.level == 3);
    CHECK(offer.missingExperience == 2710);
    c.level = 10;
    c.experience = 1048576;
    offer = trainingOffer(rules, c, 10.0, 15, 19);
    CHECK(offer.kind == mm6r::rules::TrainingOffer::Kind::Train);
    CHECK(offer.cost == 81);
    train(rules, c);
    CHECK(c.level == 11);
    CHECK(c.skillPoints == 6);
    c.level = 15;
    CHECK(trainingOffer(rules, c, 10.0, 15, 0).kind == mm6r::rules::TrainingOffer::Kind::AtMaximum);
    CHECK(trainingOffer(rules, c, 10.0, std::nullopt, 0).kind == mm6r::rules::TrainingOffer::Kind::Train);
}

TEST_CASE("trade: teachers make a skill Expert from level 4 for its price") {
    const auto rules = mm6Trade();
    CHECK(rules.expertLevel == 4);
    CHECK(expertCost(rules, "fire") == 1000);
    CHECK(expertCost(rules, "bodybuilding") == 500);
    CHECK(expertCost(rules, "blaster") == 2000);
    CHECK_FALSE(expertCost(rules, "sword").has_value());
    // The topics: 224 Fire Magic Expertise, 225 Master of Fire, 214 Ancient
    // Weapon Expertise, 248 Expert Body Building, 258 Expert Learning.
    using mm6r::rules::TeacherOffer;
    const auto fire = teacherTopic(rules, 224);
    REQUIRE(fire.has_value());
    CHECK(fire->skill == "fire");
    CHECK(fire->mastery == Mastery::Expert);
    CHECK(teacherTopic(rules, 225)->mastery == Mastery::Master);
    CHECK(teacherTopic(rules, 214)->skill == "blaster");
    CHECK(teacherTopic(rules, 248)->skill == "bodybuilding");
    CHECK(teacherTopic(rules, 258)->skill == "learning");
    CHECK_FALSE(teacherTopic(rules, 199).has_value());
    CHECK_FALSE(teacherTopic(rules, 260).has_value());
    // Measured: no Fire, Fire 3, Fire 4.
    CHECK(teacherOffer(rules, {.level = 0, .mastery = Mastery::None}, *fire).kind ==
          TeacherOffer::Kind::NoSkill);
    CHECK(teacherOffer(rules, {.level = 3, .mastery = Mastery::Basic}, *fire).kind ==
          TeacherOffer::Kind::NotReady);
    const auto offer = teacherOffer(rules, {.level = 4, .mastery = Mastery::Basic}, *fire);
    CHECK(offer.kind == TeacherOffer::Kind::Teach);
    CHECK(offer.cost == 1000);
    CHECK(teacherOffer(rules, {.level = 4, .mastery = Mastery::Expert}, *fire).kind ==
          TeacherOffer::Kind::Already);
}

TEST_CASE("trade: parseTradeRules names what is missing") {
    const auto bad = mm6r::rules::parseTradeRules(R"({"trade": {}})", "a.json");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().context == "a.json: trade.merchant");
}

TEST_CASE("trade: prices read from the exe where the measured rules part from them") {
    const auto rules = mm6Trade();
    // A shop never pays more than the value: 28 + 90 of 100.
    CHECK(salePrice(rules, 100, 1.5, 90, false) == 100);
    // Repairing divides by 6 less the multiplier: the same as 1.5 + 3 at 1.5, not at 2.
    CHECK(repairPrice(rules, 600, 2.0, 0) == 150);
    // Merchant lowers repairs, never below a third.
    CHECK(repairPrice(rules, 600, 1.5, 19) == 107);
    CHECK(repairPrice(rules, 600, 1.5, 80) == 44);
    // Identifying costs 50 a point of the multiplier (measured: 75 at The Common Defense).
    CHECK(identifyPrice(rules, 1.5, 0) == 75);
    CHECK(identifyPrice(rules, 1.5, 80) == 25);
    // Training costs more a tier of the class and never falls below a third.
    CHECK(mm6r::rules::trainingCost(rules, 1, 10, 10.0, 0) == 200);
    CHECK(mm6r::rules::trainingCost(rules, 2, 10, 10.0, 0) == 300);
    CHECK(mm6r::rules::trainingCost(rules, 0, 10, 10.0, 80) == 33);
}
