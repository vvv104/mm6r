#include "mm6r/rules/trade.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <string>
#include <system_error>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr int kPercent = 100;
constexpr double kRounding = 1e-9; // multipliers like 1.5 times whole values are exact; guard the rest

// A multiplier as the exe keeps it, a float (2DEvents.txt read into one).
double asStored(double multiplier) noexcept {
    return static_cast<double>(static_cast<float>(multiplier));
}

int roundedDown(double value) noexcept {
    return static_cast<int>(std::floor(value + kRounding));
}

} // namespace

int servicePrice(const TradeRules& rules, int price, int discount) noexcept {
    const int lowered = std::max(price * (kPercent - discount) / kPercent, price / rules.serviceFloorDivisor);
    return std::max(1, lowered);
}

namespace {

// The whole number at `key` of `object`, from `least` on.
Result<int> wholeAt(const nlohmann::json& object, const char* key, int least, const std::string& at) {
    const auto value = object.find(key);
    if (value == object.end() || !value->is_number_integer() || value->get<int>() < least) {
        return makeError(std::format("a whole number from {} is required", least),
                         std::format("{}.{}", at, key));
    }
    return value->get<int>();
}

// The object at `key` of `root`.
Result<const nlohmann::json*> objectAt(const nlohmann::json& root, const char* key, const std::string& at) {
    const auto value = root.find(key);
    if (value == root.end() || !value->is_object()) {
        return makeError("an object is required", std::format("{}{}", at, key));
    }
    return &*value;
}

Result<void> readTrade(const nlohmann::json& root, std::string_view source, TradeRules& out) {
    const auto at = std::format("{}: ", source);
    const auto trade = objectAt(root, "trade", at);
    if (!trade) {
        return trade.error();
    }
    const auto& t = *trade.value();
    const auto merchant = objectAt(t, "merchant", at + "trade.");
    if (!merchant) {
        return merchant.error();
    }
    const auto base = wholeAt(*merchant.value(), "base", 0, at + "trade.merchant");
    if (!base) {
        return base.error();
    }
    out.merchantBase = base.value();
    const auto perLevel = merchant.value()->find("perLevel");
    if (perLevel == merchant.value()->end() || !perLevel->is_array() || perLevel->size() != 3) {
        return makeError("three whole numbers are required", at + "trade.merchant.perLevel");
    }
    for (std::size_t i = 0; i < 3; ++i) {
        if (!(*perLevel)[i].is_number_integer()) {
            return makeError("three whole numbers are required", at + "trade.merchant.perLevel");
        }
        out.merchantPerLevel.at(i) = (*perLevel)[i].get<int>();
    }
    if (const auto hirelings = merchant.value()->find("hirelings"); hirelings != merchant.value()->end()) {
        if (!hirelings->is_object()) {
            return makeError("an object is required", at + "trade.merchant.hirelings");
        }
        for (const auto& [named, bonus] : hirelings->items()) {
            std::uint32_t profession = 0;
            const auto* const end = named.data() + named.size();
            const auto [stop, error] = std::from_chars(named.data(), end, profession);
            if (error != std::errc() || stop != end || !bonus.is_number_integer()) {
                return makeError("a profession's number and a whole number are required",
                                 std::format("{}trade.merchant.hirelings.{}", at, named));
            }
            out.merchantHirelings.emplace_back(profession, bonus.get<int>());
        }
    }
    const auto value = wholeAt(t, "bonusValuePerStrength", 0, at + "trade");
    if (!value) {
        return value.error();
    }
    out.bonusValuePerStrength = value.value();
    const auto times = wholeAt(t, "specialTimesUpTo", 1, at + "trade");
    if (!times) {
        return times.error();
    }
    out.specialTimesUpTo = times.value();
    const auto sale = objectAt(t, "sale", at + "trade.");
    if (!sale) {
        return sale.error();
    }
    const auto add = sale.value()->find("multiplierAdd");
    if (add == sale.value()->end() || !add->is_number() || add->get<double>() < 0.0) {
        return makeError("a number from 0 is required", at + "trade.sale.multiplierAdd");
    }
    out.saleMultiplierAdd = add->get<double>();
    const auto divisor = wholeAt(*sale.value(), "generalStoreDivisor", 1, at + "trade.sale");
    const auto minimum = wholeAt(*sale.value(), "minimum", 0, at + "trade.sale");
    if (!divisor) {
        return divisor.error();
    }
    if (!minimum) {
        return minimum.error();
    }
    out.generalStoreSaleDivisor = divisor.value();
    out.minimumSale = minimum.value();
    const auto repair = objectAt(t, "repair", at + "trade.");
    if (!repair) {
        return repair.error();
    }
    const auto repairFrom = repair.value()->find("from");
    if (repairFrom == repair.value()->end() || !repairFrom->is_number() || repairFrom->get<double>() <= 0.0) {
        return makeError("a number above 0 is required", at + "trade.repair.from");
    }
    out.repairFrom = repairFrom->get<double>();
    const auto identify = wholeAt(t, "identifyPerMultiplier", 0, at + "trade");
    if (!identify) {
        return identify.error();
    }
    out.identifyPerMultiplier = identify.value();
    const auto floor = wholeAt(t, "serviceFloorDivisor", 1, at + "trade");
    if (!floor) {
        return floor.error();
    }
    out.serviceFloorDivisor = floor.value();
    const auto journeys = objectAt(t, "journeys", at + "trade.");
    if (!journeys) {
        return journeys.error();
    }
    for (const auto& [type, entry] : journeys.value()->items()) {
        if (type == "free") {
            if (!entry.is_array()) {
                return makeError("an array of house numbers is required", at + "trade.journeys.free");
            }
            for (const auto& number : entry) {
                if (!number.is_number_unsigned()) {
                    return makeError("an array of house numbers is required", at + "trade.journeys.free");
                }
                out.freeJourneyHouses.push_back(number.get<std::uint32_t>());
            }
            continue;
        }
        if (!entry.is_number_integer()) {
            return makeError("a whole number is required", std::format("{}trade.journeys.{}", at, type));
        }
        out.journeyCosts.emplace_back(type, entry.get<int>());
    }
    return {};
}

Result<void> readTraining(const nlohmann::json& root, std::string_view source, TradeRules& out) {
    const auto at = std::format("{}: ", source);
    const auto training = objectAt(root, "training", at);
    if (!training) {
        return training.error();
    }
    const auto experience = wholeAt(*training.value(), "experience", 1, at + "training");
    if (!experience) {
        return experience.error();
    }
    out.trainingExperience = experience.value();
    const auto byTier = training.value()->find("costByTier");
    if (byTier == training.value()->end() || !byTier->is_array() || byTier->size() != 3) {
        return makeError("three whole numbers are required", at + "training.costByTier");
    }
    for (std::size_t i = 0; i < 3; ++i) {
        if (!(*byTier)[i].is_number_integer()) {
            return makeError("three whole numbers are required", at + "training.costByTier");
        }
        out.trainingCostByTier.at(i) = (*byTier)[i].get<int>();
    }
    const auto points = objectAt(*training.value(), "skillPoints", at + "training.");
    if (!points) {
        return points.error();
    }
    const auto base = wholeAt(*points.value(), "base", 0, at + "training.skillPoints");
    const auto per = wholeAt(*points.value(), "perLevels", 1, at + "training.skillPoints");
    if (!base) {
        return base.error();
    }
    if (!per) {
        return per.error();
    }
    out.skillPointsBase = base.value();
    out.skillPointsPerLevels = per.value();
    const auto time = objectAt(*training.value(), "time", at + "training.");
    if (!time) {
        return time.error();
    }
    const auto dawn = wholeAt(*time.value(), "dawn", 0, at + "training.time");
    const auto more = wholeAt(*time.value(), "hoursMore", 0, at + "training.time");
    if (!dawn) {
        return dawn.error();
    }
    if (!more) {
        return more.error();
    }
    out.trainingDawn = dawn.value();
    out.trainingHoursMore = more.value();
    const auto each = time.value()->find("per");
    if (each == time.value()->end() || (*each != "visit" && *each != "level")) {
        return makeError("visit or level is required", at + "training.time.per");
    }
    out.trainingByLevel = *each == "level";
    const auto maximum = objectAt(*training.value(), "maximumLevels", at + "training.");
    if (!maximum) {
        return maximum.error();
    }
    for (const auto& [key, value] : maximum.value()->items()) {
        std::uint32_t house = 0;
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), house);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || !value.is_number_integer() ||
            value.get<int>() < 1) {
            return makeError("houses to levels from 1 are required",
                             std::format("{}training.maximumLevels.{}", at, key));
        }
        out.hallMaximumLevels.emplace(house, value.get<int>());
    }
    return {};
}

Result<TradeRules::MasterNeeds> readMasterNeeds(const nlohmann::json& needs, const std::string& where) {
    if (!needs.is_object()) {
        return makeError("an object is required", where);
    }
    TradeRules::MasterNeeds out;
    const auto whole = [&](std::string_view key) -> Result<std::optional<std::int64_t>> {
        const auto found = needs.find(key);
        if (found == needs.end()) {
            return std::optional<std::int64_t>{};
        }
        if (!found->is_number_integer()) {
            return makeError("a whole number is required", std::format("{}.{}", where, key));
        }
        return std::optional<std::int64_t>{found->get<std::int64_t>()};
    };
    for (const auto* key :
         {"cost", "level", "reputationAtLeast", "reputationAtMost", "partyExperienceThousands"}) {
        const auto value = whole(key);
        if (!value) {
            return value.error();
        }
        if (!value.value()) {
            continue;
        }
        const auto v = *value.value();
        const std::string_view k = key;
        if (k == "cost") {
            out.cost = static_cast<int>(v);
        } else if (k == "level") {
            out.level = static_cast<int>(v);
        } else if (k == "reputationAtLeast") {
            out.reputationAtLeast = static_cast<int>(v);
        } else if (k == "reputationAtMost") {
            out.reputationAtMost = static_cast<int>(v);
        } else {
            out.partyExperienceThousands = v;
        }
    }
    if (const auto classes = needs.find("classes"); classes != needs.end()) {
        if (!classes->is_array()) {
            return makeError("an array of class keys is required", where + ".classes");
        }
        for (const auto& key : *classes) {
            if (!key.is_string()) {
                return makeError("an array of class keys is required", where + ".classes");
            }
            out.classes.push_back(key.get<std::string>());
        }
    }
    if (const auto awards = needs.find("awards"); awards != needs.end()) {
        if (!awards->is_array()) {
            return makeError("an array of award numbers is required", where + ".awards");
        }
        for (const auto& award : *awards) {
            if (!award.is_number_unsigned()) {
                return makeError("an array of award numbers is required", where + ".awards");
            }
            out.awards.push_back(award.get<std::size_t>());
        }
    }
    if (const auto statistic = needs.find("statistic"); statistic != needs.end()) {
        const auto which = statistic->is_object() && statistic->size() == 1
                               ? statisticOf(statistic->begin().key())
                               : std::nullopt;
        if (!which || !statistic->begin()->is_number_integer()) {
            return makeError("one statistic and a whole number are required", where + ".statistic");
        }
        out.statistic = std::pair{*which, statistic->begin()->get<int>()};
    }
    if (const auto carries = needs.find("carries"); carries != needs.end()) {
        if (!carries->is_string()) {
            return makeError("a skill of ITEMS.TXT is required", where + ".carries");
        }
        out.carries = carries->get<std::string>();
    }
    return out;
}

Result<void> readTeachers(const nlohmann::json& root, std::string_view source, TradeRules& out) {
    const auto at = std::format("{}: ", source);
    const auto teachers = objectAt(root, "teachers", at);
    if (!teachers) {
        return teachers.error();
    }
    const auto level = wholeAt(*teachers.value(), "expertLevel", 1, at + "teachers");
    if (!level) {
        return level.error();
    }
    out.expertLevel = level.value();
    const auto defaultCost = wholeAt(*teachers.value(), "expertCost", 0, at + "teachers");
    if (!defaultCost) {
        return defaultCost.error();
    }
    out.expertCost = defaultCost.value();
    const auto costs = objectAt(*teachers.value(), "expertCosts", at + "teachers.");
    if (!costs) {
        return costs.error();
    }
    const auto first = wholeAt(*teachers.value(), "firstTopic", 1, at + "teachers");
    if (!first) {
        return first.error();
    }
    out.firstTeacherTopic = static_cast<std::uint32_t>(first.value());
    const auto membership = objectAt(*teachers.value(), "membership", at + "teachers.");
    if (!membership) {
        return membership.error();
    }
    const auto firstJoin = wholeAt(*membership.value(), "firstTopic", 1, at + "teachers.membership");
    if (!firstJoin) {
        return firstJoin.error();
    }
    out.firstMembershipTopic = static_cast<std::uint32_t>(firstJoin.value());
    const auto firstAward = wholeAt(*membership.value(), "firstAward", 0, at + "teachers.membership");
    if (!firstAward) {
        return firstAward.error();
    }
    out.firstMembershipAward = firstAward.value();
    const auto prices = membership.value()->find("prices");
    if (prices == membership.value()->end() || !prices->is_array() || prices->empty() ||
        !std::ranges::all_of(
            *prices, [](const nlohmann::json& p) { return p.is_number_integer() && p.get<int>() >= 0; })) {
        return makeError("an array of whole numbers from 0 is required", at + "teachers.membership.prices");
    }
    out.membershipPrices = prices->get<std::vector<int>>();
    const auto skills = teachers.value()->find("skills");
    if (skills == teachers.value()->end() || !skills->is_array()) {
        return makeError("an array of skill keys is required", at + "teachers.skills");
    }
    for (const auto& skill : *skills) {
        if (!skill.is_string()) {
            return makeError("an array of skill keys is required", at + "teachers.skills");
        }
        out.teacherSkills.push_back(skill.get<std::string>());
    }
    for (const auto& [skill, cost] : costs.value()->items()) {
        if (!cost.is_number_integer() || cost.get<int>() < 0) {
            return makeError("a whole number from 0 is required",
                             std::format("{}teachers.expertCosts.{}", at, skill));
        }
        out.expertCosts.emplace_back(skill, cost.get<int>());
    }
    const auto masters = objectAt(*teachers.value(), "master", at + "teachers.");
    if (!masters) {
        return masters.error();
    }
    for (const auto& [skill, needs] : masters.value()->items()) {
        auto read = readMasterNeeds(needs, std::format("{}teachers.master.{}", at, skill));
        if (!read) {
            return read.error();
        }
        out.masters.emplace_back(skill, std::move(read).value());
    }
    return {};
}

} // namespace

int merchantDiscount(const TradeRules& rules, SkillLevel merchant,
                     std::span<const std::uint32_t> hired) noexcept {
    int level = merchant.mastery == Mastery::None ? 0 : merchant.level;
    for (const auto& [profession, bonus] : rules.merchantHirelings) {
        if (std::ranges::find(hired, profession) != hired.end()) {
            level += bonus;
        }
    }
    if (level == 0) {
        return 0;
    }
    const auto mastery = std::max(static_cast<std::size_t>(merchant.mastery), std::size_t{1});
    return rules.merchantBase + (level * rules.merchantPerLevel.at(mastery - 1));
}

int itemValue(const TradeRules& rules, int baseValue, int bonusStrength, int specialWorth) noexcept {
    if (bonusStrength > 0 || specialWorth <= 0) {
        return baseValue + (bonusStrength * rules.bonusValuePerStrength);
    }
    return specialWorth > rules.specialTimesUpTo ? baseValue + specialWorth : baseValue * specialWorth;
}

int buyPrice(int value, double multiplier, int discount) noexcept {
    const auto asked = roundedDown(value * asStored(multiplier));
    return std::max(value, asked * (kPercent - discount) / kPercent);
}

int salePrice(const TradeRules& rules, int value, double multiplier, int discount,
              bool generalStore) noexcept {
    int paid =
        roundedDown(value / (asStored(multiplier) + rules.saleMultiplierAdd)) + (value * discount / kPercent);
    paid = std::min(paid, value);
    if (generalStore) {
        paid /= rules.generalStoreSaleDivisor;
    }
    return std::max(rules.minimumSale, paid);
}

int repairPrice(const TradeRules& rules, int value, double multiplier, int discount) noexcept {
    return servicePrice(rules, roundedDown(value / (rules.repairFrom - asStored(multiplier))), discount);
}

int identifyPrice(const TradeRules& rules, double multiplier, int discount) noexcept {
    return servicePrice(rules, roundedDown(asStored(multiplier) * rules.identifyPerMultiplier), discount);
}

int guildLessonPrice(const TradeRules& rules, std::string_view type, double multiplier,
                     int discount) noexcept {
    const auto cost =
        std::ranges::find_if(rules.guildLessonCosts, [&](const auto& entry) { return entry.first == type; });
    const int base = cost != rules.guildLessonCosts.end() ? cost->second : rules.guildLessonCost;
    return servicePrice(rules, roundedDown(base * asStored(multiplier)), discount);
}

int journeyPrice(const TradeRules& rules, std::string_view type, std::uint32_t number, double multiplier,
                 int discount) noexcept {
    const auto cost =
        std::ranges::find_if(rules.journeyCosts, [&](const auto& entry) { return entry.first == type; });
    if (cost == rules.journeyCosts.end() ||
        std::ranges::find(rules.freeJourneyHouses, number) != rules.freeJourneyHouses.end()) {
        return 0;
    }
    return servicePrice(rules, roundedDown(cost->second * asStored(multiplier)), discount);
}

int trainingCost(const TradeRules& rules, int tier, int level, double multiplier, int discount) noexcept {
    const auto byTier = rules.trainingCostByTier.at(static_cast<std::size_t>(std::clamp(tier, 0, 2)));
    return servicePrice(rules, roundedDown(byTier * asStored(multiplier) * level), discount);
}

std::int64_t experienceToTrain(const TradeRules& rules, int level) noexcept {
    const auto l = static_cast<std::int64_t>(level);
    return rules.trainingExperience * l * (l + 1) / 2;
}

int skillPointsForLevel(const TradeRules& rules, int newLevel) noexcept {
    return rules.skillPointsBase + (newLevel / rules.skillPointsPerLevels);
}

std::optional<int> expertCost(const TradeRules& rules, std::string_view skill) noexcept {
    const auto found =
        std::ranges::find_if(rules.expertCosts, [&](const auto& entry) { return entry.first == skill; });
    if (found == rules.expertCosts.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::optional<int> hallMaximumLevel(const TradeRules& rules, std::uint32_t house) {
    const auto found = rules.hallMaximumLevels.find(house);
    if (found == rules.hallMaximumLevels.end()) {
        return std::nullopt;
    }
    return found->second;
}

TrainingOffer trainingOffer(const TradeRules& rules, const Character& character, double multiplier,
                            std::optional<int> maximumLevel, int discount) {
    TrainingOffer offer{.level = character.level + 1};
    if (maximumLevel && character.level >= *maximumLevel) {
        offer.kind = TrainingOffer::Kind::AtMaximum;
        return offer;
    }
    const auto needed = experienceToTrain(rules, character.level);
    if (character.experience < needed) {
        offer.kind = TrainingOffer::Kind::NeedExperience;
        offer.missingExperience = needed - character.experience;
        return offer;
    }
    offer.cost = trainingCost(rules, character.tier, character.level, multiplier, discount);
    return offer;
}

void train(const TradeRules& rules, Character& character) {
    ++character.level;
    character.skillPoints += skillPointsForLevel(rules, character.level);
}

std::int64_t trainingMinutes(const TradeRules& rules, int hour, int minute, int before, int after) noexcept {
    constexpr int kHoursPerDay = 24;
    constexpr std::int64_t kMinutesPerHour = 60;
    int times = std::max(after - before, 0);
    if (!rules.trainingByLevel) {
        times = before == 0 ? std::min(times, 1) : 0;
    }
    std::int64_t minutes = 0;
    for (; times > 0; --times) {
        const int tillDawn = rules.trainingDawn - hour + (hour < rules.trainingDawn ? 0 : kHoursPerDay);
        minutes += ((tillDawn + rules.trainingHoursMore) * kMinutesPerHour) - minute;
        // The next begins when this one ends.
        hour = (rules.trainingDawn + rules.trainingHoursMore) % kHoursPerDay;
        minute = 0;
    }
    return minutes;
}

TrainingSpan trainingSpan(std::int64_t minutes) noexcept {
    constexpr std::int64_t kMinutesPerHour = 60;
    constexpr std::int64_t kHoursPerDay = 24;
    const auto hours = (std::max<std::int64_t>(minutes, 0) + kMinutesPerHour - 1) / kMinutesPerHour;
    return {.days = hours / kHoursPerDay, .hours = hours % kHoursPerDay};
}

std::int64_t trainingDays(std::int64_t minutes) noexcept {
    constexpr std::int64_t kMinutesPerDay = std::int64_t{24} * 60;
    return (std::max<std::int64_t>(minutes, 0) + kMinutesPerDay - 1) / kMinutesPerDay;
}

PartyTraining partyTraining(const TradeRules& rules, std::span<const Character> characters, double multiplier,
                            std::optional<int> maximumLevel, std::span<const int> discounts, int most) {
    PartyTraining out;
    // Only what the offers look at changes.
    std::vector<int> levels;
    for (const auto& character : characters) {
        levels.push_back(character.level);
    }
    Character at;
    while (!characters.empty() && out.levels < most) {
        std::int64_t cost = 0;
        for (std::size_t i = 0; i < characters.size(); ++i) {
            at.level = levels[i];
            at.tier = characters[i].tier;
            at.experience = characters[i].experience;
            const auto offer =
                trainingOffer(rules, at, multiplier, maximumLevel, i < discounts.size() ? discounts[i] : 0);
            if (offer.kind != TrainingOffer::Kind::Train) {
                return out;
            }
            cost += offer.cost;
            ++levels[i];
        }
        out.cost += cost;
        ++out.levels;
    }
    return out;
}

std::optional<TeacherTopic> teacherTopic(const TradeRules& rules, std::uint32_t event) noexcept {
    if (event < rules.firstTeacherTopic) {
        return std::nullopt;
    }
    const auto index = event - rules.firstTeacherTopic;
    if (index / 2 >= rules.teacherSkills.size()) {
        return std::nullopt;
    }
    return TeacherTopic{.skill = rules.teacherSkills[index / 2],
                        .mastery = index % 2 == 0 ? Mastery::Expert : Mastery::Master};
}

std::optional<MembershipTopic> membershipTopic(const TradeRules& rules, std::uint32_t event) noexcept {
    if (event < rules.firstMembershipTopic || rules.firstMembershipTopic == 0) {
        return std::nullopt;
    }
    const std::size_t guild = event - rules.firstMembershipTopic;
    if (guild >= rules.membershipPrices.size()) {
        return std::nullopt;
    }
    return MembershipTopic{.guild = guild,
                           .price = rules.membershipPrices[guild],
                           .award = rules.firstMembershipAward + static_cast<int>(guild)};
}

TeacherOffer teacherOffer(const TradeRules& rules, const TeacherAsker& asker, TeacherTopic topic) {
    const auto current = asker.skill;
    if (current.mastery == Mastery::None) {
        return {.kind = TeacherOffer::Kind::NoSkill};
    }
    if (current.mastery >= topic.mastery) {
        return {.kind = TeacherOffer::Kind::Already};
    }
    if (topic.mastery == Mastery::Expert) {
        if (current.level < rules.expertLevel) {
            return {.kind = TeacherOffer::Kind::NotReady};
        }
        return {.kind = TeacherOffer::Kind::Teach,
                .cost = expertCost(rules, topic.skill).value_or(rules.expertCost)};
    }
    if (current.mastery != Mastery::Expert) {
        return {.kind = TeacherOffer::Kind::NeedExpert};
    }
    const auto found =
        std::ranges::find_if(rules.masters, [&](const auto& entry) { return entry.first == topic.skill; });
    if (found == rules.masters.end()) {
        return {.kind = TeacherOffer::Kind::NotKnown};
    }
    const auto& needs = found->second;
    const auto hasAward = [&](std::size_t award) {
        return award / 8 < asker.awards.size() && (asker.awards[award / 8] & (0x80U >> (award % 8))) != 0;
    };
    const bool byClass = needs.classes.empty() && needs.awards.empty()
                             ? true
                             : std::ranges::find(needs.classes, asker.classKey) != needs.classes.end() ||
                                   std::ranges::any_of(needs.awards, hasAward);
    const bool ready =
        current.level >= needs.level && byClass &&
        (!needs.statistic ||
         asker.statistics.at(static_cast<std::size_t>(needs.statistic->first)) >= needs.statistic->second) &&
        (needs.carries.empty() || std::ranges::find(asker.carried, needs.carries) != asker.carried.end()) &&
        (!needs.reputationAtLeast || asker.reputation >= *needs.reputationAtLeast) &&
        (!needs.reputationAtMost || asker.reputation <= *needs.reputationAtMost) &&
        asker.partyExperience / 1000 >= needs.partyExperienceThousands;
    if (!ready) {
        return {.kind = TeacherOffer::Kind::NotReady};
    }
    return {.kind = TeacherOffer::Kind::Teach, .cost = needs.cost};
}

Result<void> readGuildLessons(const nlohmann::json& root, std::string_view source, TradeRules& out) {
    const auto at = std::format("{}: teachers.guilds", source);
    const auto teachers = root.find("teachers");
    if (teachers == root.end() || !teachers->is_object()) {
        return makeError("an object is required", std::format("{}: teachers", source));
    }
    const auto guilds = teachers->find("guilds");
    if (guilds == teachers->end() || !guilds->is_object()) {
        return makeError("an object is required", at);
    }
    const auto cost = wholeAt(*guilds, "cost", 1, at);
    if (!cost) {
        return cost.error();
    }
    out.guildLessonCost = cost.value();
    const auto costs = guilds->find("costs");
    if (costs == guilds->end() || !costs->is_object()) {
        return makeError("an object is required", at + ".costs");
    }
    for (const auto& [type, entry] : costs->items()) {
        if (!entry.is_number_integer() || entry.get<int>() < 1) {
            return makeError("a whole number from 1 is required", std::format("{}.costs.{}", at, type));
        }
        out.guildLessonCosts.emplace_back(type, entry.get<int>());
    }
    const auto houses = guilds->find("houses");
    if (houses == guilds->end() || !houses->is_object()) {
        return makeError("an object is required", at + ".houses");
    }
    for (const auto& [number, entry] : houses->items()) {
        const auto where = std::format("{}.houses.{}", at, number);
        std::uint32_t house = 0;
        if (std::from_chars(number.data(), number.data() + number.size(), house).ec != std::errc{} ||
            !entry.is_object()) {
            return makeError("a house number with an object is required", where);
        }
        TradeRules::GuildHouse guild;
        const auto list = entry.find("skills");
        if (list == entry.end() || !list->is_array() || list->empty()) {
            return makeError("an array of skills is required", where + ".skills");
        }
        for (const auto& skill : *list) {
            if (!skill.is_string()) {
                return makeError("an array of skills is required", where + ".skills");
            }
            guild.skills.push_back(skill.get<std::string>());
        }
        if (entry.contains("award")) {
            const auto award = wholeAt(entry, "award", 1, where);
            if (!award) {
                return award.error();
            }
            guild.award = award.value();
        }
        out.guildHouses.emplace(house, std::move(guild));
    }
    return {};
}

Result<TradeRules> parseTradeRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    TradeRules rules;
    for (const auto read : {&readTrade, &readTraining, &readTeachers, &readGuildLessons}) {
        if (auto done = read(root, source, rules); !done) {
            return done.error();
        }
    }
    return rules;
}

} // namespace mm6r::rules
