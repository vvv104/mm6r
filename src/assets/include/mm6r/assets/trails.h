#pragma once

#include "mm6r/core/types.h"

#include <span>
#include <vector>

namespace mm6r::assets {

// The trails flying things leave behind them (05-rendering.md, the user's
// design): the smoke after a fireball, the water stirred under it. A trail
// is a row of marks: where, when and in what sector each was left, and the
// size of what left it.
struct TrailMark {
    Vec3 at{0.0f};
    double born = 0.0;
    u16 sector = 0;
    float size = 0.0f;
    float fire = 0.0f; // the share of its life a puff of smoke still burns
};

// Leaves in `marks` a mark at each of `now` (where things are this moment;
// their `born` not read) with no mark left in the last quarter second within
// `apart` of it, born `seconds`; and drops the marks `life` old or more, or
// born after `seconds` (the time gone back: a map entered anew).
void leaveTrail(std::vector<TrailMark>& marks, std::span<const TrailMark> now, double seconds, float apart,
                float life);

} // namespace mm6r::assets
