// Prices measured in the original's shops, guild, hall and teachers of New
// Sorpigal (08): a weapon shop and a guild of multiplier 1.5, a general store
// of 2, a hall of 10.
#include "mm6r/rules/trade.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

using mm6r::rules::Mastery;
using mm6r::rules::SkillLevel;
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

mm6r::rules::TeacherAsker asking(mm6r::rules::SkillLevel skill) {
    return {.skill = skill,
            .classKey = "sorcerer",
            .awards = {},
            .statistics = {},
            .carried = {},
            .reputation = 0,
            .partyExperience = 0};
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

TEST_CASE("trade: a special bonus adds its worth, or times the value up to 10 (read from the exe)") {
    const auto rules = mm6Trade();
    CHECK(rules.specialTimesUpTo == 10);
    CHECK(itemValue(rules, 700, 0, 500) == 1200);
    CHECK(itemValue(rules, 700, 0, 2) == 1400);
    CHECK(itemValue(rules, 700, 0, 10) == 7000);
    CHECK(itemValue(rules, 700, 0, 0) == 700);
    CHECK(itemValue(rules, 700, 2, 500) == 900); // a standard bonus first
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
    // Read from the exe: by house, as 2DEvents.txt notes them ("Max level = 15").
    CHECK(mm6r::rules::hallMaximumLevel(rules, 79) == 15);
    CHECK(mm6r::rules::hallMaximumLevel(rules, 84) == 100);
    CHECK(mm6r::rules::hallMaximumLevel(rules, 82) == 65535); // "No Max"
    CHECK_FALSE(mm6r::rules::hallMaximumLevel(rules, 1).has_value());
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

TEST_CASE("trade: training lasts till nine in the morning a week after the next dawn, read from the exe") {
    const auto rules = mm6Trade();
    CHECK(mm6r::rules::trainingMinutes(rules, 10, 0, 0, 1) == ((8 * 24) - 1) * 60);
    CHECK(mm6r::rules::trainingMinutes(rules, 5, 0, 0, 1) == ((8 * 24) + 4) * 60);
    CHECK(mm6r::rules::trainingMinutes(rules, 17, 20, 0, 1) == (((8 * 24) - 8) * 60) - 20);
    CHECK(mm6r::rules::trainingMinutes(rules, 4, 30, 0, 1) == (((7 * 24) + 5) * 60) - 30);
    // Once a visit, or for each level more than anyone gained before.
    CHECK(mm6r::rules::trainingMinutes(rules, 10, 0, 0, 3) == ((8 * 24) - 1) * 60);
    CHECK(mm6r::rules::trainingMinutes(rules, 9, 0, 1, 2) == 0);
    auto byLevel = rules;
    byLevel.trainingByLevel = true;
    CHECK(mm6r::rules::trainingMinutes(byLevel, 10, 0, 0, 3) == ((3 * 8 * 24) - 1) * 60);
    CHECK(mm6r::rules::trainingMinutes(byLevel, 9, 0, 1, 2) == 8 * 24 * 60);
    CHECK(mm6r::rules::trainingMinutes(byLevel, 9, 0, 2, 2) == 0);
    CHECK(mm6r::rules::trainingMinutes(byLevel, 9, 0, 2, 1) == 0);
}

TEST_CASE("trade: a training's minutes told in days and hours, an hour begun counting whole") {
    using mm6r::rules::trainingSpan;
    CHECK(trainingSpan(0).days == 0);
    CHECK(trainingSpan(0).hours == 0);
    CHECK(trainingSpan(61).days == 0);
    CHECK(trainingSpan(61).hours == 2);
    CHECK(trainingSpan(24 * 60).days == 1);
    CHECK(trainingSpan(24 * 60).hours == 0);
    CHECK(trainingSpan((((8 * 24) - 8) * 60) - 20).days == 7);
    CHECK(trainingSpan((((8 * 24) - 8) * 60) - 20).hours == 16);
}

TEST_CASE("trade: a training's minutes told in whole days, a day begun counting whole") {
    using mm6r::rules::trainingDays;
    CHECK(trainingDays(0) == 0);
    CHECK(trainingDays(1) == 1);
    CHECK(trainingDays(24 * 60) == 1);
    CHECK(trainingDays((24 * 60) + 1) == 2);
    CHECK(trainingDays((((8 * 24) - 3) * 60)) == 8);
}

TEST_CASE("trade: everyone trains together by the levels all of them may gain") {
    const auto rules = mm6Trade();
    constexpr int kMany = 1000;
    std::array<mm6r::rules::Character, 4> party{};
    for (auto& c : party) {
        c.level = 2;
        c.experience = 10000; // to level 5
    }
    party[1].experience = 6000; // to level 4
    const std::array<int, 4> discounts{};
    const auto offered = [&](int most, std::optional<int> hall = 15) {
        return partyTraining(rules, party, 10.0, hall, discounts, most);
    };
    const auto one = offered(1);
    CHECK(one.levels == 1);
    CHECK(one.cost == 4 * 20);
    const auto all = offered(kMany);
    CHECK(all.levels == 2);
    CHECK(all.cost == 4 * (20 + 30));
    CHECK(offered(kMany, 3).levels == 1); // no more than the hall teaches
    party[2].experience = 2000;
    CHECK(offered(1).levels == 0);
}

TEST_CASE("trade: teachers make a skill Expert from level 4 for its price") {
    const auto rules = mm6Trade();
    CHECK(rules.expertLevel == 4);
    CHECK(expertCost(rules, "fire") == 1000);
    CHECK(expertCost(rules, "bodybuilding") == 500);
    CHECK_FALSE(expertCost(rules, "blaster").has_value()); // the usual price
    CHECK(rules.expertCost == 2000);
    // The topics: 224 Fire Magic Expertise, 225 Master of Fire, 214 Ancient
    // Weapon Expertise, 248 Expert Body Building, 258 Expert Learning.
    using mm6r::rules::TeacherOffer;
    const auto topic = [&](std::uint32_t event) {
        return teacherTopic(rules, event)
            .value_or(mm6r::rules::TeacherTopic{.skill = {}, .mastery = Mastery::None});
    };
    REQUIRE(teacherTopic(rules, 224).has_value());
    const auto fire = topic(224);
    CHECK(fire.skill == "fire");
    CHECK(fire.mastery == Mastery::Expert);
    CHECK(topic(225).mastery == Mastery::Master);
    CHECK(topic(214).skill == "blaster");
    CHECK(topic(248).skill == "bodybuilding");
    CHECK(topic(258).skill == "learning");
    CHECK_FALSE(teacherTopic(rules, 199).has_value());
    CHECK_FALSE(teacherTopic(rules, 260).has_value());
    // Measured: no Fire, Fire 3, Fire 4.
    CHECK(teacherOffer(rules, asking({.level = 0, .mastery = Mastery::None}), fire).kind ==
          TeacherOffer::Kind::NoSkill);
    CHECK(teacherOffer(rules, asking({.level = 3, .mastery = Mastery::Basic}), fire).kind ==
          TeacherOffer::Kind::NotReady);
    const auto offer = teacherOffer(rules, asking({.level = 4, .mastery = Mastery::Basic}), fire);
    CHECK(offer.kind == TeacherOffer::Kind::Teach);
    CHECK(offer.cost == 1000);
    CHECK(teacherOffer(rules, asking({.level = 4, .mastery = Mastery::Expert}), fire).kind ==
          TeacherOffer::Kind::Already);
    // Blaster at the usual price.
    CHECK(teacherOffer(rules, asking({.level = 4, .mastery = Mastery::Basic}), topic(214)).cost == 2000);
}

TEST_CASE("trade: the topics of joining a guild, its price and award, read from the exe") {
    const auto rules = mm6Trade();
    // 381 Elemental Guild Membership, 383 Buccaneer's Lair, 397 Dark Guild.
    const auto elemental = mm6r::rules::membershipTopic(rules, 381);
    REQUIRE(elemental.has_value());
    CHECK(elemental.value_or(mm6r::rules::MembershipTopic{}).guild == 0);
    CHECK(elemental.value_or(mm6r::rules::MembershipTopic{}).price == 100);
    CHECK(elemental.value_or(mm6r::rules::MembershipTopic{}).award == 64); // Joined the Elemental Guild
    CHECK(mm6r::rules::membershipTopic(rules, 383).value_or(mm6r::rules::MembershipTopic{}).price == 25);
    const auto dark = mm6r::rules::membershipTopic(rules, 397).value_or(mm6r::rules::MembershipTopic{});
    CHECK(dark.price == 1000);
    CHECK(dark.award == 80); // Joined the Dark Guild
    CHECK_FALSE(mm6r::rules::membershipTopic(rules, 380).has_value());
    CHECK_FALSE(mm6r::rules::membershipTopic(rules, 398).has_value());
}

TEST_CASE("trade: what Master needs, read from the exe") {
    const auto rules = mm6Trade();
    using mm6r::rules::TeacherOffer;
    using Kind = TeacherOffer::Kind;
    const auto master = [&](std::string_view skill) {
        for (std::uint32_t event = 200; event < 260; ++event) {
            const auto topic = teacherTopic(rules, event);
            if (topic && topic->skill == skill && topic->mastery == Mastery::Master) {
                return *topic;
            }
        }
        FAIL("no topic");
        return mm6r::rules::TeacherTopic{};
    };
    const SkillLevel expert8{.level = 8, .mastery = Mastery::Expert};
    // Expert first.
    CHECK(teacherOffer(rules, asking({.level = 12, .mastery = Mastery::Basic}), master("fire")).kind ==
          Kind::NeedExpert);
    // A level: Fire from 12, for 4000.
    CHECK(teacherOffer(rules, asking({.level = 11, .mastery = Mastery::Expert}), master("fire")).kind ==
          Kind::NotReady);
    const auto fire = teacherOffer(rules, asking({.level = 12, .mastery = Mastery::Expert}), master("fire"));
    CHECK(fire.kind == Kind::Teach);
    CHECK(fire.cost == 4000);
    // A class or its honorary award: Sword for a Cavalier or a Champion, free.
    auto knight = asking(expert8);
    knight.classKey = "knight";
    CHECK(teacherOffer(rules, knight, master("sword")).kind == Kind::NotReady);
    knight.classKey = "cavalier";
    CHECK(teacherOffer(rules, knight, master("sword")).cost == 0);
    CHECK(teacherOffer(rules, knight, master("sword")).kind == Kind::Teach);
    std::array<std::uint8_t, 64> awards{};
    awards[2] = 0x80U >> 1; // award 17, Honorary Cavalier
    auto honorary = asking(expert8);
    honorary.classKey = "knight";
    honorary.awards = awards;
    CHECK(teacherOffer(rules, honorary, master("sword")).kind == Kind::Teach);
    // A statistic: Dagger needs Speed 40.
    auto quick = asking(expert8);
    quick.statistics[static_cast<std::size_t>(mm6r::rules::Statistic::Speed)] = 39;
    CHECK(teacherOffer(rules, quick, master("dagger")).kind == Kind::NotReady);
    quick.statistics[static_cast<std::size_t>(mm6r::rules::Statistic::Speed)] = 40;
    CHECK(teacherOffer(rules, quick, master("dagger")).cost == 5000);
    // An item carried: Blaster needs one.
    auto armed = asking({.level = 4, .mastery = Mastery::Expert});
    CHECK(teacherOffer(rules, armed, master("blaster")).kind == Kind::NotReady);
    armed.carried = {"Blaster"};
    CHECK(teacherOffer(rules, armed, master("blaster")).kind == Kind::Teach);
    // The party's reputation: Light from 1000, Dark to -1000.
    auto good = asking({.level = 1, .mastery = Mastery::Expert});
    good.reputation = 999;
    CHECK(teacherOffer(rules, good, master("light")).kind == Kind::NotReady);
    good.reputation = 1000;
    CHECK(teacherOffer(rules, good, master("light")).kind == Kind::Teach);
    CHECK(teacherOffer(rules, good, master("dark")).kind == Kind::NotReady);
    // The party's experience: Diplomacy from 200 000.
    auto wise = asking({.level = 1, .mastery = Mastery::Expert});
    wise.partyExperience = 199'999;
    CHECK(teacherOffer(rules, wise, master("diplomacy")).kind == Kind::NotReady);
    wise.partyExperience = 200'000;
    CHECK(teacherOffer(rules, wise, master("diplomacy")).cost == 2500);
    // Axe: Expert is all it needs, and it is free.
    CHECK(teacherOffer(rules, asking({.level = 1, .mastery = Mastery::Expert}), master("axe")).kind ==
          Kind::Teach);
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

TEST_CASE("trade: a journey costs by the kind of its house, read from the exe") {
    const auto rules = mm6Trade();
    // A stable 25 × the multiplier, a boat 50 (found in the exe at 0x49cecf),
    // less the discount, never below a third.
    CHECK(journeyPrice(rules, "Stables", 48, 2.0, 0) == 50);
    CHECK(journeyPrice(rules, "Boats", 57, 2.0, 0) == 100);
    CHECK(journeyPrice(rules, "Boats", 57, 2.0, 80) == 33);
    // The Queen Catherine takes the party for nothing.
    CHECK(journeyPrice(rules, "Boats", 59, 2.0, 0) == 0);
    CHECK(journeyPrice(rules, "Weapon Shop", 1, 2.0, 0) == 0);
}

TEST_CASE(
    "guildLessonPrice: 500, 250 or 356 by the guild x its multiplier, less Merchant, read from the exe") {
    const auto rules = mm6Trade();
    CHECK(mm6r::rules::guildLessonPrice(rules, "Fire Guild", 2.0, 0) == 1000);
    CHECK(mm6r::rules::guildLessonPrice(rules, "Merc Guild", 1.5, 0) == 375);
    CHECK(mm6r::rules::guildLessonPrice(rules, "Thieves Guild", 1.5, 0) == 534);
    CHECK(mm6r::rules::guildLessonPrice(rules, "Merc Guild", 1.5, 10) == 337);
    CHECK(mm6r::rules::guildLessonPrice(rules, "Merc Guild", 1.5, 90) == 125); // never below a third
}

TEST_CASE("the guilds teach the exe's skills, the fighters' and thieves' guilds by their own awards") {
    const auto rules = mm6Trade();
    REQUIRE(rules.guildHouses.contains(141));
    CHECK(rules.guildHouses.at(141).skills ==
          std::vector<std::string>{"sword", "axe", "spear", "staff", "leather"});
    CHECK(rules.guildHouses.at(141).award == 69);
    REQUIRE(rules.guildHouses.contains(119));
    CHECK(rules.guildHouses.at(119).skills == std::vector<std::string>{"fire", "learning"});
    CHECK(rules.guildHouses.at(119).award == 0); // its kind's
    CHECK(rules.guildHouses.size() == 34);
}
