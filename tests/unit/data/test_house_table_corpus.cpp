// Corpus test: 2DEvents.txt and GLOBAL.TXT parse, and every house a map
// script enters is in the table. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/evt.h"
#include "mm6r/data/house_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <set>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::TabTable;

namespace {

TabTable tableOf(const LodArchive& icons, const std::string& name) {
    const auto bytes = mm6r::data::unpackDataFile(icons.data(name).value(), name).value();
    return TabTable::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), name)
        .value();
}

} // namespace

TEST_CASE("data: the houses of 2DEvents.txt are those the map scripts enter" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto houses = mm6r::data::HouseTable::parse(tableOf(icons.value(), "2devents.txt"));
    CHECK(houses.houses().size() == 557);
    const auto* store = houses.find(42);
    REQUIRE(store != nullptr);
    CHECK(store->type == "General Store");
    CHECK(store->opens == 5);
    CHECK(store->closes == 22);

    std::size_t entered = 0;
    std::set<std::uint32_t> missing;
    for (const auto& entry : icons.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 ||
            (name.substr(name.size() - 4) != ".evt" && name.substr(name.size() - 4) != ".EVT")) {
            continue;
        }
        const auto bytes = mm6r::data::unpackDataFile(icons.value().data(entry), name);
        REQUIRE(bytes.ok());
        const auto script = mm6r::data::EvtScript::parse(bytes.value(), name);
        REQUIRE(script.ok());
        for (const auto& step : script.value().steps()) {
            if (step.op != static_cast<std::uint8_t>(mm6r::data::EvtOp::SpeakInHouse) ||
                step.args.size() != 4) {
                continue;
            }
            const auto number = static_cast<std::uint32_t>(step.args[0]) |
                                (static_cast<std::uint32_t>(step.args[1]) << 8U) |
                                (static_cast<std::uint32_t>(step.args[2]) << 16U) |
                                (static_cast<std::uint32_t>(step.args[3]) << 24U);
            ++entered;
            if (houses.find(number) == nullptr) {
                missing.insert(number);
            }
        }
    }
    CHECK(entered > 400);
    // Only the end of the Hive (event 60) enters numbers past the table.
    CHECK(missing == std::set<std::uint32_t>{600, 601});

    const auto text = mm6r::data::GlobalText::parse(tableOf(icons.value(), "global.txt"));
    CHECK(text.at(414).find("%d") != std::string_view::npos); // the opening hours of a closed house
}
