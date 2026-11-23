#include "mm6r/game/event_vm.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

using mm6r::data::EvtOp;
using mm6r::data::EvtScript;
using mm6r::data::EvtStep;
using mm6r::game::EventHost;
using mm6r::game::EventVM;

namespace {

// A script built record by record: event, step, opcode, argument bytes.
class ScriptBuilder {
public:
    ScriptBuilder& add(std::uint16_t event, std::uint8_t step, EvtOp op,
                       std::initializer_list<int> args = {}) {
        return add(event, step, static_cast<std::uint8_t>(op), args);
    }
    ScriptBuilder& add(std::uint16_t event, std::uint8_t step, std::uint8_t op,
                       std::initializer_list<int> args) {
        m_bytes.push_back(static_cast<std::byte>(4 + args.size()));
        m_bytes.push_back(static_cast<std::byte>(event & 0xFFU));
        m_bytes.push_back(static_cast<std::byte>(event >> 8U));
        m_bytes.push_back(static_cast<std::byte>(step));
        m_bytes.push_back(static_cast<std::byte>(op));
        for (const int value : args) {
            m_bytes.push_back(static_cast<std::byte>(value));
        }
        return *this;
    }
    [[nodiscard]] EvtScript build() const { return EvtScript::parse(m_bytes, "test.evt").value(); }

private:
    std::vector<std::byte> m_bytes;
};

// Records what the VM asks and hands over; answers from its fields.
class RecordingHost : public EventHost {
public:
    void perform(const EvtStep& step) override { performed.push_back(step.op); }
    bool compare(std::uint8_t variable, std::int32_t value) override {
        log.push_back("compare " + std::to_string(variable) + " " + std::to_string(value));
        return compareResult;
    }
    void change(std::uint8_t variable, Change how, std::int32_t value) override {
        std::string name = "set";
        if (how == Change::Add) {
            name = "add";
        } else if (how == Change::Subtract) {
            name = "subtract";
        }
        log.push_back(name + " " + std::to_string(variable) + " " + std::to_string(value));
    }
    bool hasSkill(std::uint8_t skill, std::uint8_t mastery, std::int32_t level) override {
        log.push_back("skill " + std::to_string(skill) + " " + std::to_string(mastery) + " " +
                      std::to_string(level));
        return skillResult;
    }
    void choosePlayer(std::uint8_t who) override { log.push_back("player " + std::to_string(who)); }
    std::size_t random(std::size_t count) override {
        log.push_back("random " + std::to_string(count));
        return randomResult;
    }

    std::vector<std::uint8_t> performed;
    std::vector<std::string> log;
    bool compareResult = false;
    bool skillResult = false;
    std::size_t randomResult = 0;
};

constexpr auto op(EvtOp value) {
    return static_cast<std::uint8_t>(value);
}

} // namespace

TEST_CASE("EventVM hands world records to the host and stops at Exit") {
    const auto script = ScriptBuilder{}
                            .add(1, 0, EvtOp::Hint, {3})
                            .add(1, 0, EvtOp::SetDoorState, {2, 1})
                            .add(1, 1, EvtOp::StatusText, {4, 0, 0, 0})
                            .add(1, 2, EvtOp::Exit, {0})
                            .add(1, 3, EvtOp::SetDoorState, {2, 0})
                            .build();
    RecordingHost host;
    EventVM vm(script, host);
    std::vector<std::uint8_t> traced;
    vm.setTrace([&traced](const EvtStep& step) { traced.push_back(step.op); });

    CHECK(vm.start(1) == EventVM::State::Finished);
    CHECK(host.performed == std::vector<std::uint8_t>{op(EvtOp::SetDoorState), op(EvtOp::StatusText)});
    CHECK(traced == std::vector<std::uint8_t>{op(EvtOp::Hint), op(EvtOp::SetDoorState), op(EvtOp::StatusText),
                                              op(EvtOp::Exit)});
    CHECK(vm.start(9) == EventVM::State::Finished);
}

TEST_CASE("EventVM starts an event at a record of it") {
    // What clicking runs, then what runs as the map loads.
    const auto script = ScriptBuilder{}
                            .add(1, 0, EvtOp::SetDoorState, {2, 1})
                            .add(1, 1, EvtOp::Exit, {0})
                            .add(1, 2, EvtOp::OnLoadMap, {0})
                            .add(1, 3, EvtOp::StatusText, {4, 0, 0, 0})
                            .build();
    RecordingHost host;
    EventVM vm(script, host);
    CHECK(vm.start(1, 3) == EventVM::State::Finished);
    CHECK(host.performed == std::vector<std::uint8_t>{op(EvtOp::StatusText)});
    // Past the last record it finishes at once.
    CHECK(vm.start(1, 4) == EventVM::State::Finished);
    CHECK(host.performed.size() == 1);
}

TEST_CASE("EventVM jumps on Compare, CheckSkill and GoTo") {
    const auto script = ScriptBuilder{}
                            .add(1, 0, EvtOp::Compare, {0x11, 5, 0, 0, 0, 3})
                            .add(1, 1, EvtOp::Add, {0x0D, 0x10, 0x27, 0, 0})
                            .add(1, 2, EvtOp::Exit, {0})
                            .add(1, 3, EvtOp::CheckSkill, {6, 2, 4, 0, 0, 0, 5})
                            .add(1, 4, EvtOp::Subtract, {0x15, 1, 0, 0, 0})
                            .add(1, 5, EvtOp::GoTo, {7})
                            .add(1, 6, EvtOp::Exit, {0})
                            .add(1, 7, EvtOp::Set, {0x10, 0xFF, 0xFF, 0xFF, 0xFF})
                            .build();
    RecordingHost host;
    EventVM vm(script, host);

    vm.start(1);
    CHECK(host.log == std::vector<std::string>{"compare 17 5", "add 13 10000"});

    host.log.clear();
    host.compareResult = true;
    host.skillResult = true;
    vm.start(1);
    CHECK(host.log == std::vector<std::string>{"compare 17 5", "skill 6 2 4", "set 16 -1"});
    CHECK(vm.missingSteps() == 0);
}

TEST_CASE("EventVM chooses the character and picks a random step") {
    const auto script = ScriptBuilder{}
                            .add(1, 0, EvtOp::ForPlayer, {4})
                            .add(1, 1, EvtOp::RandomGoTo, {2, 0, 3, 0, 4, 0})
                            .add(1, 2, EvtOp::Set, {1, 2, 0, 0, 0})
                            .add(1, 3, EvtOp::Set, {1, 3, 0, 0, 0})
                            .add(1, 4, EvtOp::Exit, {0})
                            .build();
    RecordingHost host;
    host.randomResult = 1;
    EventVM vm(script, host);
    vm.start(1);
    CHECK(host.log == std::vector<std::string>{"player 4", "random 3", "set 1 3"});
}

TEST_CASE("EventVM waits for the answer to a question") {
    const auto script = ScriptBuilder{}
                            .add(1, 0, EvtOp::Question, {14, 0, 0, 0, 15, 0, 0, 0, 16, 0, 0, 0, 3})
                            .add(1, 1, EvtOp::StatusText, {17, 0, 0, 0})
                            .add(1, 2, EvtOp::Exit, {0})
                            .add(1, 3, EvtOp::ShowMessage, {18, 0, 0, 0})
                            .build();
    RecordingHost host;
    EventVM vm(script, host);

    REQUIRE(vm.start(1) == EventVM::State::Question);
    REQUIRE(vm.question() != nullptr);
    CHECK(vm.question()->op == op(EvtOp::Question));
    CHECK(host.performed.empty());
    CHECK(vm.answer(false) == EventVM::State::Finished);
    CHECK(vm.question() == nullptr);
    CHECK(host.performed == std::vector<std::uint8_t>{op(EvtOp::StatusText)});

    host.performed.clear();
    REQUIRE(vm.start(1) == EventVM::State::Question);
    CHECK(vm.answer(true) == EventVM::State::Finished);
    CHECK(host.performed == std::vector<std::uint8_t>{op(EvtOp::ShowMessage)});
    // An answer with no question pending changes nothing.
    CHECK(vm.answer(true) == EventVM::State::Finished);
}

TEST_CASE("EventVM counts missing steps, unknown opcodes and endless runs") {
    const auto script = ScriptBuilder{}
                            .add(1, 0, EvtOp::GoTo, {9})
                            .add(2, 0, std::uint8_t{99}, {1, 2})
                            .add(2, 1, EvtOp::SetDoorState, {1, 1})
                            .add(3, 0, EvtOp::GoTo, {0})
                            .build();
    RecordingHost host;
    EventVM vm(script, host);

    CHECK(vm.start(1) == EventVM::State::Finished);
    CHECK(vm.missingSteps() == 1);

    vm.start(2);
    CHECK(vm.unknownOps() == 1);
    CHECK(host.performed == std::vector<std::uint8_t>{op(EvtOp::SetDoorState)});

    CHECK(vm.start(3) == EventVM::State::Finished);
    CHECK(vm.stoppedRuns() == 1);
}
