#include "mm6r/data/evt.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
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

TEST_CASE("moveToMapOf reads where a step sends the party") {
    mm6r::data::EvtStep step;
    step.op = static_cast<std::uint8_t>(EvtOp::MoveToMap);
    // x 601, y -2 (0xFFFFFFFE), z 177, yaw 1400, pitch 0, speed 0, entrance 171, dialog 5, "D01.blv".
    step.args = bytes({0x59, 0x02, 0, 0, 0xFE, 0xFF, 0xFF, 0xFF, 177, 0,   0,   0,   0x78, 0x05, 0,   0, 0, 0,
                       0,    0,    0, 0, 0,    0,    171,  5,    'D', '0', '1', '.', 'b',  'l',  'v', 0});
    const auto move = mm6r::data::moveToMapOf(step);
    REQUIRE(move.has_value());
    CHECK(move->position == std::array<std::int32_t, 3>{601, -2, 177});
    CHECK(move->yaw == 1400);
    CHECK(move->entrance == 171);
    CHECK(move->dialog == 5);
    CHECK(move->map == "D01.blv");

    // "0" names the map the party is on.
    step.args = bytes({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, '0', 0});
    REQUIRE(mm6r::data::moveToMapOf(step).has_value());
    CHECK(mm6r::data::moveToMapOf(step)->map.empty());

    step.args.resize(20);
    CHECK_FALSE(mm6r::data::moveToMapOf(step).has_value());
    step.op = static_cast<std::uint8_t>(EvtOp::Exit);
    CHECK_FALSE(mm6r::data::moveToMapOf(step).has_value());
}

TEST_CASE("npcTopicOf and npcMoveOf read what an event does to a person") {
    mm6r::data::EvtStep step;
    step.op = static_cast<std::uint8_t>(EvtOp::SetNpcTopic);
    // Person 291's first topic becomes event 4.
    step.args = bytes({0x23, 0x01, 0, 0, 0, 4, 0, 0, 0});
    auto topic = mm6r::data::npcTopicOf(step);
    REQUIRE(topic.has_value());
    CHECK(topic->npc == 291);
    CHECK(topic->slot == 0);
    CHECK(topic->event == 4);
    step.args = bytes({1, 0, 0, 0, 2, 0x2C, 0x01, 0, 0});
    topic = mm6r::data::npcTopicOf(step);
    REQUIRE(topic.has_value());
    CHECK(topic->slot == 2);
    CHECK(topic->event == 300);
    step.args.resize(8);
    CHECK_FALSE(mm6r::data::npcTopicOf(step).has_value());
    CHECK_FALSE(mm6r::data::npcMoveOf(step).has_value()); // not a MoveNpc

    step.op = static_cast<std::uint8_t>(EvtOp::MoveNpc);
    // Person 43 moves into house 486.
    step.args = bytes({43, 0, 0, 0, 0xE6, 0x01, 0, 0});
    const auto move = mm6r::data::npcMoveOf(step);
    REQUIRE(move.has_value());
    CHECK(move->npc == 43);
    CHECK(move->house == 486);
    CHECK_FALSE(mm6r::data::npcTopicOf(step).has_value());
    step.args.resize(7);
    CHECK_FALSE(mm6r::data::npcMoveOf(step).has_value());
}

TEST_CASE("timerOf reads when a timer goes off") {
    mm6r::data::EvtStep step;
    step.op = static_cast<std::uint8_t>(EvtOp::SetTimer);
    // Every 10 half-minutes, as the traps of the Sewer.
    step.args = bytes({0, 0, 0, 0, 0, 0, 10, 0, 0, 0});
    auto timer = mm6r::data::timerOf(step);
    REQUIRE(timer.has_value());
    CHECK(timer->interval == 10);
    CHECK_FALSE(timer->yearly);
    CHECK_FALSE(timer->monthly);
    CHECK_FALSE(timer->weekly);
    CHECK_FALSE(timer->longTimer);

    // Once a month, as a well that gives its bonus again.
    step.op = static_cast<std::uint8_t>(EvtOp::OnLongTimer);
    step.args = bytes({0, 1, 0, 0, 0, 0, 0, 0, 0, 0});
    timer = mm6r::data::timerOf(step);
    REQUIRE(timer.has_value());
    CHECK(timer->monthly);
    CHECK(timer->longTimer);
    CHECK(timer->interval == 0);

    // Every day at 12:30:01; a year, a week; an interval of more than a byte.
    step.args = bytes({1, 0, 1, 12, 30, 1, 0x2C, 0x01, 0, 0});
    timer = mm6r::data::timerOf(step);
    REQUIRE(timer.has_value());
    CHECK(timer->yearly);
    CHECK(timer->weekly);
    CHECK(timer->hour == 12);
    CHECK(timer->minute == 30);
    CHECK(timer->second == 1);
    CHECK(timer->interval == 300);

    step.args.resize(9);
    CHECK_FALSE(mm6r::data::timerOf(step).has_value());
    step.op = static_cast<std::uint8_t>(EvtOp::OnLoadMap);
    step.args = bytes({0});
    CHECK_FALSE(mm6r::data::timerOf(step).has_value());
}

TEST_CASE("parseEvtStrings splits the strings at NUL") {
    const auto strings = parseEvtStrings(bytes({'D', 'o', 'o', 'r', 0, 0, 'T', 'r', 'e', 'e', 0}));
    CHECK(strings == std::vector<std::string>{"Door", "", "Tree"});
    CHECK(parseEvtStrings(bytes({'a'})) == std::vector<std::string>{"a"});
    CHECK(parseEvtStrings({}).empty());
}
