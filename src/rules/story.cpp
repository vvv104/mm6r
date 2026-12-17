#include "mm6r/rules/story.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <numeric>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

StoryRules::Death deathOf(const nlohmann::json& d) {
    return {.kind = d.at("kind").get<int>(),
            .quest = d.at("quest").get<std::int32_t>(),
            .sound = d.at("sound").get<std::uint32_t>()};
}

} // namespace

const StoryRules::Ending* StoryRules::endingOf(std::uint32_t house) const noexcept {
    const auto found = std::ranges::find(endings, house, &Ending::house);
    return found != endings.end() ? &*found : nullptr;
}

Result<StoryRules> parseStory(std::string_view json, std::string_view source) {
    const auto where = std::format("{}: story", source);
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    const auto story = root.is_object() ? root.find("story") : root.end();
    if (!root.is_object() || story == root.end() || !story->is_object()) {
        return makeError("an object is required", where);
    }
    StoryRules out;
    try {
        for (const auto& e : story->at("endings")) {
            out.endings.push_back({.house = e.at("house").get<std::uint32_t>(),
                                   .won = e.value("won", false),
                                   .videos = e.at("videos").get<std::vector<std::string>>(),
                                   .picture = e.at("picture").get<std::string>(),
                                   .text = e.at("text").get<std::string>()});
        }
        out.endingTexts = story->at("endingTexts").get<std::array<std::size_t, 10>>();
        out.thanksTexts = story->at("thanksTexts").get<std::vector<std::size_t>>();
        for (const auto& f : story->at("films")) {
            out.films.push_back({.house = f.at("house").get<std::uint32_t>(),
                                 .item = f.value("item", 0),
                                 .moved = f.value("moved", false),
                                 .film = f.value("film", std::string()),
                                 .then = f.at("then").get<std::uint32_t>()});
        }
        out.exitPlaces = story->at("exitPlaces").get<std::vector<std::array<int, 4>>>();
        out.queen = deathOf(story->at("queen"));
        const auto& reactor = story->at("reactor");
        out.reactor = {.death = deathOf(reactor),
                       .map = reactor.at("map").get<std::string>(),
                       .item = reactor.at("item").get<std::int32_t>(),
                       .escaped = reactor.at("escaped").get<std::int32_t>(),
                       .lost = reactor.at("lost").get<std::uint32_t>(),
                       .monsters = reactor.at("monsters").get<std::vector<std::array<int, 5>>>(),
                       .doors = reactor.at("doors").get<std::vector<std::array<int, 2>>>(),
                       .place = reactor.at("place").get<std::array<int, 3>>()};
        const auto& vote = story->at("vote");
        out.vote = {.topic = vote.at("topic").get<std::uint32_t>(),
                    .text = vote.at("text").get<std::size_t>(),
                    .firstHouse = vote.at("firstHouse").get<std::uint32_t>(),
                    .houses = vote.at("houses").get<std::uint32_t>(),
                    .asked = vote.at("asked").get<std::int32_t>(),
                    .firstQuest = vote.at("firstQuest").get<std::int32_t>(),
                    .agreed = vote.at("agreed").get<std::int32_t>()};
        const auto& lost = story->at("lost");
        out.lost = {.topic = lost.at("topic").get<std::uint32_t>(),
                    .foundText = lost.at("foundText").get<std::size_t>(),
                    .noneText = lost.at("noneText").get<std::size_t>(),
                    .first = lost.at("first").get<std::int32_t>(),
                    .firstAfter = lost.at("firstAfter").get<std::int32_t>(),
                    .items = lost.at("items").get<std::vector<std::pair<std::int32_t, std::int32_t>>>()};
        const auto& escape = story->at("escape");
        out.escape = {.npc = escape.at("npc").get<std::uint32_t>(),
                      .quest = escape.at("quest").get<std::int32_t>(),
                      .event = escape.at("event").get<std::uint32_t>()};
        const auto& prison = story->at("prison");
        out.prison = {.pictures = prison.at("pictures").get<std::array<int, 2>>(),
                      .reputation = prison.at("reputation").get<int>(),
                      .house = prison.at("house").get<std::uint32_t>(),
                      .days = prison.at("days").get<int>(),
                      .award = prison.at("award").get<std::size_t>(),
                      .text = prison.at("text").get<std::size_t>()};
    } catch (const std::exception& e) {
        return makeError(std::format("does not read: {}", e.what()), where);
    }
    return out;
}

EndingScore endingScore(std::int64_t minutesPlayed, std::span<const std::int64_t> experience,
                        int daysPerMonth, int monthsPerYear) noexcept {
    constexpr std::int64_t kMinutesPerDay = std::int64_t{24} * 60;
    const auto days = std::max<std::int64_t>(minutesPlayed, 0) / kMinutesPerDay;
    const auto months = days / std::max(daysPerMonth, 1);
    const auto total = std::accumulate(experience.begin(), experience.end(), std::int64_t{0});
    return {.years = static_cast<int>(months / std::max(monthsPerYear, 1)),
            .months = static_cast<int>(months % std::max(monthsPerYear, 1)),
            .days = static_cast<int>(days % std::max(daysPerMonth, 1)),
            .score = static_cast<std::uint64_t>(std::max<std::int64_t>(total, 0) /
                                                std::max<std::int64_t>(days, 1))};
}

} // namespace mm6r::rules
