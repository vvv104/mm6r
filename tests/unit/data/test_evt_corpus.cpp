// Corpus test: the script of every map of MapStats.txt and global.evt parse,
// every opcode is in the MM6 table and has the argument size the table
// gives. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/evt.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/data/tab_table.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <ostream>
#include <set>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::EvtScript;
using mm6r::data::LodArchive;

namespace {

std::string stem(std::string_view file) {
    return std::string(file.substr(0, file.find('.')));
}

} // namespace

TEST_CASE("data: every map script uses only known opcodes with their argument sizes" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto statsBytes =
        mm6r::data::unpackDataFile(icons.value().data("mapstats.txt").value(), "mapstats.txt");
    REQUIRE(statsBytes.ok());
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(statsBytes.value().data()), statsBytes.value().size()),
        "mapstats.txt");
    REQUIRE(table.ok());

    // Some maps may share a file; each script is checked once.
    std::set<std::string> scripts{"global.evt"};
    const auto stats = mm6r::data::MapStats::parse(table.value());
    for (const auto& map : stats.maps()) {
        std::string name = stem(map.file) + ".evt";
        for (char& c : name) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        scripts.insert(name);
    }

    std::size_t steps = 0;
    std::size_t moves = 0;
    std::size_t timers = 0;
    std::size_t events = 0;
    std::set<int> opcodes;
    for (const auto& name : scripts) {
        const auto entry = icons.value().data(name);
        REQUIRE_MESSAGE(entry.ok(), name);
        const auto bytes = mm6r::data::unpackDataFile(entry.value(), name);
        REQUIRE_MESSAGE(bytes.ok(), name);
        const auto script = EvtScript::parse(bytes.value(), name);
        if (!script) {
            FAIL(script.error().message, " ", script.error().context);
        }
        events += script.value().events().size();
        for (const auto& step : script.value().steps()) {
            ++steps;
            const auto info = mm6r::data::evtOpInfo(step.op);
            REQUIRE_MESSAGE(info.has_value(), name, " event ", step.event, " opcode ", int{step.op});
            opcodes.insert(step.op);
            if (info->endsWithText) {
                // The name is NUL-terminated and holds no other NUL.
                REQUIRE(step.args.size() > info->argBytes);
                std::size_t nuls = 0;
                for (std::size_t i = info->argBytes; i < step.args.size(); ++i) {
                    nuls += step.args[i] == std::byte{0} ? 1 : 0;
                }
                CHECK_MESSAGE((nuls == 1 && step.args.back() == std::byte{0}), name, " event ", step.event);
                // The name of MoveToMap is a map's file, or "0" for the map it is on.
                if (const auto move = mm6r::data::moveToMapOf(step)) {
                    ++moves;
                    std::string map = move->map;
                    std::ranges::transform(map, map.begin(), [](char c) {
                        return (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : c;
                    });
                    CHECK_MESSAGE((map.empty() || map.ends_with(".odm") || map.ends_with(".blv")), name,
                                  " event ", step.event, " ", move->map);
                }
            } else {
                CHECK_MESSAGE(step.args.size() == info->argBytes, name, " event ", step.event, " ",
                              info->name);
            }
            if (step.op == static_cast<std::uint8_t>(mm6r::data::EvtOp::SetTimer) ||
                step.op == static_cast<std::uint8_t>(mm6r::data::EvtOp::OnLongTimer)) {
                CHECK_MESSAGE(mm6r::data::timerOf(step).has_value(), name, " event ", step.event);
                ++timers;
            }
        }
    }
    CHECK(scripts.size() == 68);
    CHECK(events == 2859);
    CHECK(steps == 14433);
    CHECK(opcodes.size() == 43);
    CHECK(moves > 150);
    CHECK(timers > 50);
}
