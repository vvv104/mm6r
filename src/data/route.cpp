#include "mm6r/data/route.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace mm6r::data {

namespace {

char lower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    while (!text.empty() && text.back() == ' ') {
        text.remove_suffix(1);
    }
    return text;
}

bool sameText(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, {}, lower, lower);
}

// The weekday a note writes, 0 Sunday .. 6 Saturday; nullopt if not one.
std::optional<int> weekdayOf(std::string_view token) {
    static constexpr std::array<std::pair<std::string_view, int>, 10> kNames{{{"su", 0},
                                                                              {"sun", 0},
                                                                              {"m", 1},
                                                                              {"tu", 2},
                                                                              {"t", 2},
                                                                              {"w", 3},
                                                                              {"th", 4},
                                                                              {"f", 5},
                                                                              {"sa", 6},
                                                                              {"s", 6}}};
    for (const auto& [name, weekday] : kNames) {
        if (sameText(token, name)) {
            return weekday;
        }
    }
    return std::nullopt;
}

// Whether `token` is an area of the outdoor grid: a letter A-E and a digit 1-3.
bool isArea(std::string_view token) {
    return token.size() == 2 && token[0] >= 'A' && token[0] <= 'E' && token[1] >= '1' && token[1] <= '3';
}

// `name` without a leading "The ", any letter case.
std::string_view withoutThe(std::string_view name) {
    constexpr std::string_view kThe = "the ";
    return name.size() > kThe.size() && sameText(name.substr(0, kThe.size()), kThe) ? name.substr(kThe.size())
                                                                                    : name;
}

bool beginsWith(std::string_view text, std::string_view start) {
    return text.size() >= start.size() && sameText(text.substr(0, start.size()), start);
}

} // namespace

bool Route::runsOn(int weekday) const noexcept {
    return weekday >= 0 && weekday < 7 && (weekdays & (1U << static_cast<unsigned>(weekday))) != 0;
}

std::optional<Route> parseRoute(std::string_view note) {
    std::vector<std::string_view> fields;
    while (true) {
        const auto comma = note.find(',');
        fields.push_back(trimmed(note.substr(0, comma)));
        if (comma == std::string_view::npos) {
            break;
        }
        note.remove_prefix(comma + 1);
    }
    if (fields.size() < 2 || fields.front().empty()) {
        return std::nullopt;
    }
    const auto days = cellNumber(fields.back());
    if (!days || *days <= 0) {
        return std::nullopt;
    }
    Route route;
    route.days = *days;
    std::string_view destination = fields.front();
    if (const auto space = destination.rfind(' ');
        space != std::string_view::npos && isArea(destination.substr(space + 1))) {
        route.area = std::string(destination.substr(space + 1));
        destination = trimmed(destination.substr(0, space));
    }
    route.destination = std::string(destination);
    if (fields.size() > 2) {
        route.weekdays = 0;
        for (std::size_t i = 1; i + 1 < fields.size(); ++i) {
            const auto weekday = weekdayOf(fields[i]);
            if (!weekday) {
                return std::nullopt;
            }
            route.weekdays =
                static_cast<std::uint8_t>(route.weekdays | (1U << static_cast<unsigned>(*weekday)));
        }
    }
    return route;
}

std::vector<Route> routes(const House& house) {
    std::vector<Route> list;
    for (const auto& note : house.notes) {
        if (auto route = parseRoute(note)) {
            list.push_back(std::move(*route));
        }
    }
    return list;
}

const MapStats::Map* routeMap(const Route& route, const MapStats& maps) {
    const auto destination = withoutThe(route.destination);
    // The same name first, so that "Free Haven" is not a dungeon named after it.
    const std::array<bool (*)(std::string_view, std::string_view), 2> matches{
        [](std::string_view name, std::string_view wanted) { return sameText(name, wanted); },
        [](std::string_view name, std::string_view wanted) {
            return beginsWith(name, wanted) || beginsWith(wanted, name);
        }};
    for (const auto match : matches) {
        for (const auto& map : maps.maps()) {
            if (!destination.empty() && match(withoutThe(map.name), destination)) {
                return &map;
            }
        }
    }
    if (route.area.empty()) {
        return nullptr;
    }
    const std::string file = "out" + route.area + ".odm";
    const auto found =
        std::ranges::find_if(maps.maps(), [&file](const auto& map) { return sameText(map.file, file); });
    return found == maps.maps().end() ? nullptr : &*found;
}

} // namespace mm6r::data
