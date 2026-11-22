#pragma once

#include "mm6r/data/house_table.h"
#include "mm6r/data/map_stats.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// A journey a stable or boat offers (03-data-formats.md), as the designers
// noted it in columns A to C of 2DEvents.txt: "<destination> [<area>],
// [<weekdays>,]<days>", such as "Castle Ironfist D3,M,W,F,2".
struct Route {
    static constexpr std::uint8_t kEveryDay = 0x7F;

    std::string destination;           // "Castle Ironfist", "Bootleg Bay East"
    std::string area;                  // "D3"; empty when not noted
    std::uint8_t weekdays = kEveryDay; // bit n: weekday n, 0 Sunday .. 6 Saturday
    int days = 0;                      // on the road

    // Whether it leaves on `weekday` (0 Sunday .. 6 Saturday).
    [[nodiscard]] bool runsOn(int weekday) const noexcept;
};

// The route of one note; nullopt for a note that is not one ("-", empty, or
// the free text of the boat Enterprise). Weekdays are M, Tu or T, W, Th, F,
// Sa or S, Su or Sun, any letter case; a route without them runs every day.
[[nodiscard]] std::optional<Route> parseRoute(std::string_view note);

// The routes of `house`, in the order of its notes.
[[nodiscard]] std::vector<Route> routes(const House& house);

// The map a route goes to: the one named as the destination or, failing that,
// whose name begins with the destination or with which the destination
// begins, any letter case and a leading "The " aside (the notes shorten and
// lengthen names: "Mist", "Bootleg Bay East");
// failing that, the outdoor map of its area (OutD3.Odm for D3). Null when
// neither is in `maps`.
[[nodiscard]] const MapStats::Map* routeMap(const Route& route, const MapStats& maps);

} // namespace mm6r::data
