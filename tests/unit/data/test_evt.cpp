#include "mm6r/data/evt.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <initializer_list>
#include <ostream>
#include <string>
#include <vector>

using mm6r::data::EvtOp;
using mm6r::data::evtOpInfo;
using mm6r::data::EvtScript;
using mm6r::data::parseEvtStrings;

namespace {

std::vector<std::byte> bytes(std::initializer_list<int> values) {
    std::vector<std::byte> out;
    for (const int value : values) {
        out.push_back(static_cast<std::byte>(value));
    }
    return out;
}

} // namespace

TEST_CASE("EvtScript reads records and groups them by event") {
    // Event 7: hint (step 0), set door 3 open (step 0), exit (step 1);
    // event 0x0102: go to step 5.
    const auto data = bytes({5, 7,    0,    0, 4,  9,    //
                             6, 7,    0,    0, 15, 3, 1, //
                             5, 7,    0,    1, 1,  0,    //
                             5, 0x02, 0x01, 0, 36, 5});
    const auto script = EvtScript::parse(data, "a.evt");
    REQUIRE(script.ok());
    const auto& value = script.value();
    REQUIRE(value.steps().size() == 4);
    CHECK(value.events() == std::vector<std::uint16_t>{7, 0x0102});

    const auto seven = value.event(7);
    REQUIRE(seven.size() == 3);
    CHECK(seven[0].op == static_cast<std::uint8_t>(EvtOp::Hint));
    CHECK(seven[1].step == 0);
    CHECK(seven[1].args == bytes({3, 1}));
    CHECK(seven[2].step == 1);
    CHECK(value.event(0x0102).front().args == bytes({5}));
    CHECK(value.event(8).empty());
}

TEST_CASE("EvtScript names what is wrong") {
    CHECK_FALSE(EvtScript::parse(bytes({5, 7, 0, 0, 4}), "short.evt").ok());
    CHECK_FALSE(EvtScript::parse(bytes({3, 7, 0, 0}), "header.evt").ok());
    const auto split = EvtScript::parse(bytes({4, 1, 0, 0, 1, 4, 2, 0, 0, 1, 4, 1, 0, 1, 1}), "split.evt");
    REQUIRE_FALSE(split.ok());
    CHECK(split.error().context.find("split.evt") != std::string::npos);
    CHECK(EvtScript::parse({}, "empty.evt").ok());
}

TEST_CASE("evtOpInfo describes the opcodes of MM6") {
    REQUIRE(evtOpInfo(15).has_value());
    const auto door = evtOpInfo(15).value_or(mm6r::data::EvtOpInfo{});
    CHECK(door.op == EvtOp::SetDoorState);
    CHECK(door.name == "SetDoorState");
    CHECK(door.argBytes == 2);
    CHECK_FALSE(door.endsWithText);
    CHECK(evtOpInfo(6).value_or(mm6r::data::EvtOpInfo{}).endsWithText);
    CHECK_FALSE(evtOpInfo(0).has_value());
    CHECK_FALSE(evtOpInfo(44).has_value());
}

TEST_CASE("parseEvtStrings splits the strings at NUL") {
    const auto strings = parseEvtStrings(bytes({'D', 'o', 'o', 'r', 0, 0, 'T', 'r', 'e', 'e', 0}));
    CHECK(strings == std::vector<std::string>{"Door", "", "Tree"});
    CHECK(parseEvtStrings(bytes({'a'})) == std::vector<std::string>{"a"});
    CHECK(parseEvtStrings({}).empty());
}
