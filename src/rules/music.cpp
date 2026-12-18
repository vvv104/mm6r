#include "mm6r/rules/music.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

bool musicNight(const MusicRules& rules, bool outdoors, int hour) {
    return outdoors && rules.nightTrack > 0 && hour > rules.nightAfter;
}

int mapTrack(const MusicRules& rules, int mapTrack, bool outdoors, int hour, const Random& random) {
    if (musicNight(rules, outdoors, hour)) {
        return rules.nightTrack;
    }
    if (const auto group = rules.groups.find(mapTrack); group != rules.groups.end() && random) {
        return mapTrack + static_cast<int>(random(static_cast<std::size_t>(group->second)));
    }
    return mapTrack;
}

Result<MusicRules> parseMusicRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto where = std::format("{}: music", source);
    const auto entry = root.find("music");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", where);
    }
    MusicRules out;
    const auto track = [](const nlohmann::json& value) {
        return value.is_number_integer() && value.get<int>() > 0;
    };
    if (const auto groups = entry->find("groups"); groups != entry->end()) {
        if (!groups->is_array()) {
            return makeError("a list is required", where + ".groups");
        }
        for (const auto& group : *groups) {
            if (!group.is_array() || group.size() != 2 || !track(group[0]) || !track(group[1])) {
                return makeError("pairs of a track and a count above 0 are required", where + ".groups");
            }
            out.groups[group[0].get<int>()] = group[1].get<int>();
        }
    }
    if (const auto night = entry->find("night"); night != entry->end()) {
        if (!night->is_object() || !night->contains("track") || !track(night->at("track")) ||
            !night->contains("after") || !night->at("after").is_number_integer()) {
            return makeError("a track and an hour are required", where + ".night");
        }
        out.nightTrack = night->at("track").get<int>();
        out.nightAfter = night->at("after").get<int>();
    }
    if (const auto title = entry->find("title"); title != entry->end()) {
        if (!title->is_object() || !title->contains("track") || !track(title->at("track")) ||
            !title->contains("from") || !title->at("from").is_number() ||
            title->at("from").get<double>() < 0.0) {
            return makeError("a track and a time are required", where + ".title");
        }
        out.titleTrack = title->at("track").get<int>();
        out.titleFrom = title->at("from").get<double>();
    }
    if (const auto story = entry->find("story"); story != entry->end()) {
        if (!track(*story)) {
            return makeError("a track is required", where + ".story");
        }
        out.storyTrack = story->get<int>();
    }
    return out;
}

} // namespace mm6r::rules
