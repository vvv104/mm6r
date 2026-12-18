#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/random.h"

#include <map>
#include <string_view>

namespace mm6r::rules {

// Which track of music plays (08-gameplay-systems.md; the `music` object of
// a rules file, found in the exe at 0x454f90, 0x4a6bc9, 0x452fd3): a map
// plays its track of MapStats.txt as the party comes to it, but a track of
// `groups` is one of as many from it on (2 one of 2 to 4), and outdoors
// after the hour `nightAfter` the track `nightTrack`; the title screen
// plays `titleTrack` from `titleFrom` seconds in, the screen of the new
// game's story `storyTrack`.
struct MusicRules {
    std::map<int, int> groups; // the first track, how many from it
    int nightTrack = 0;        // 0 for none
    int nightAfter = 0;
    int titleTrack = 0;
    double titleFrom = 0.0;
    int storyTrack = 0;
};

// The track a map of track `mapTrack` (0 none) plays as the party comes to
// it, outdoors or not, at the hour `hour` (0 to 23); 0 for none.
[[nodiscard]] int mapTrack(const MusicRules& rules, int mapTrack, bool outdoors, int hour,
                           const Random& random);

// Whether the night's track is the one, outdoors or not, at the hour `hour`.
[[nodiscard]] bool musicNight(const MusicRules& rules, bool outdoors, int hour);

[[nodiscard]] core::Result<MusicRules> parseMusicRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
