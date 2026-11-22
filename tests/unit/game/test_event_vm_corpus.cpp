// Corpus test: every event of every map script and global.evt runs to its
// end under a host that answers every test both ways. Needs MM6R_DATA_PATH;
// skipped otherwise.

#include "mm6r/data/evt.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/game/event_vm.h"

#include <doctest/doctest.h>

#include <cctype>
#include <cstddef>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "support/data_path.h"

using mm6r::data::EvtScript;
using mm6r::data::LodArchive;
using mm6r::game::EventHost;
using mm6r::game::EventVM;

namespace {

// Answers every test with `yes`, except a Compare against a value the event
// has subtracted since (scripts clear a quest bit and test it again);
// picks the first random step.
class FixedHost : public EventHost {
public:
    explicit FixedHost(bool yes) : m_yes(yes) {}
    void perform(const mm6r::data::EvtStep& /*step*/) override { ++performed; }
    bool compare(std::uint8_t variable, std::int32_t value) override {
        return m_yes && !m_cleared.contains({variable, value});
    }
    void change(std::uint8_t variable, Change how, std::int32_t value) override {
        if (how == Change::Subtract) {
            m_cleared.insert({variable, value});
        } else {
            m_cleared.erase({variable, value});
        }
    }
    bool hasSkill(std::uint8_t /*skill*/, std::uint8_t /*mastery*/, std::int32_t /*level*/) override {
        return m_yes;
    }
    void choosePlayer(std::uint8_t /*who*/) override {}
    std::size_t random(std::size_t /*count*/) override { return 0; }

    std::size_t performed = 0;

private:
    bool m_yes;
    std::set<std::pair<std::uint8_t, std::int32_t>> m_cleared;
};

std::set<std::string> scriptNames(const LodArchive& icons) {
    const auto bytes = mm6r::data::unpackDataFile(icons.data("mapstats.txt").value(), "mapstats.txt").value();
    const auto table =
        mm6r::data::TabTable::parse(
            std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), "mapstats.txt")
            .value();
    std::set<std::string> names{"global.evt"};
    const auto stats = mm6r::data::MapStats::parse(table);
    for (const auto& map : stats.maps()) {
        std::string name = map.file.substr(0, map.file.find('.')) + ".evt";
        for (char& c : name) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        names.insert(name);
    }
    return names;
}

} // namespace

TEST_CASE("data: every event of every map script runs to its end" * doctest::skip(!mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());

    std::size_t events = 0;
    std::size_t questions = 0;
    std::size_t unknown = 0;
    std::size_t missing = 0;
    std::size_t stopped = 0;
    std::size_t performed = 0;
    for (const auto& name : scriptNames(icons.value())) {
        const auto bytes = mm6r::data::unpackDataFile(icons.value().data(name).value(), name);
        REQUIRE_MESSAGE(bytes.ok(), name);
        const auto script = EvtScript::parse(bytes.value(), name);
        REQUIRE_MESSAGE(script.ok(), name);
        for (const bool yes : {false, true}) {
            FixedHost host(yes);
            EventVM vm(script.value(), host);
            for (const auto event : script.value().events()) {
                auto state = vm.start(event);
                while (state == EventVM::State::Question) {
                    ++questions;
                    state = vm.answer(yes);
                }
                events += yes ? 1 : 0;
            }
            unknown += vm.unknownOps();
            missing += vm.missingSteps();
            stopped += vm.stoppedRuns();
            performed += host.performed;
            CHECK_MESSAGE(vm.missingSteps() == 0, name, yes ? " yes" : " no");
            CHECK_MESSAGE(vm.stoppedRuns() == 0, name, yes ? " yes" : " no");
        }
    }
    CHECK(events == 2859);
    CHECK(unknown == 0);
    CHECK(missing == 0);
    CHECK(stopped == 0);
    CHECK(questions > 0);
    CHECK(performed > 0);
}
