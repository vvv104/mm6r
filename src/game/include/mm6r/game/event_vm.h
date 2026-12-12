#pragma once

#include "mm6r/data/evt.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

namespace mm6r::game {

// What the game does for the event VM (08-gameplay-systems.md): the records
// that change the world or show something, and the questions about the
// party's state that the VM's control flow needs.
class EventHost {
public:
    enum class Change { Add, Subtract, Set };

    EventHost() = default;
    EventHost(const EventHost&) = default;
    EventHost& operator=(const EventHost&) = default;
    EventHost(EventHost&&) = default;
    EventHost& operator=(EventHost&&) = default;
    virtual ~EventHost() = default;

    // A record the VM does not run itself (doors, textures, messages...).
    virtual void perform(const data::EvtStep& step) = 0;
    // Compare: whether variable `variable` passes the test against `value`.
    virtual bool compare(std::uint8_t variable, std::int32_t value) = 0;
    // Add, Subtract, Set.
    virtual void change(std::uint8_t variable, Change how, std::int32_t value) = 0;
    // CheckSkill: whether the chosen character has the skill at the mastery and level.
    virtual bool hasSkill(std::uint8_t skill, std::uint8_t mastery, std::int32_t level) = 0;
    // ForPlayer: which character the following records act on.
    virtual void choosePlayer(std::uint8_t who) = 0;
    // RandomGoTo: a number in [0, count).
    virtual std::size_t random(std::size_t count) = 0;
    // Whether the record just performed stops the event to wait for the
    // player (a passage asked, the exe's way: it goes on from the next
    // record when the party goes through).
    virtual bool waits() { return false; }
    // Whether the change just made stops the event there (the exe's:
    // Subtract of more gold than the party has takes none and ends it).
    virtual bool stops() { return false; }
    // Whether the record is passed over.
    virtual bool skips(const data::EvtStep& /*step*/) { return false; }
};

// Runs the events of one map script (08-gameplay-systems.md).
class EventVM {
public:
    enum class State {
        Finished, // Exit, the end of the event or a jump to a missing step
        Question, // waiting for answer()
        Waiting,  // a record the host waits with (EventHost::waits); next() goes on
    };

    // A run stops after this many records.
    static constexpr std::size_t kStepLimit = 10000;

    // Both must outlive the VM.
    EventVM(const data::EvtScript& script, EventHost& host);

    // Called with every record run.
    void setTrace(std::function<void(const data::EvtStep&)> trace) { m_trace = std::move(trace); }

    // Runs event `event` from its record `first` (0 its first); an event
    // the script lacks, or one without that record, finishes at once.
    State start(std::uint16_t event, std::size_t first = 0);
    // After State::Question: whether the player typed a right answer.
    State answer(bool right);

    // The record a run goes on from (after State::Waiting).
    [[nodiscard]] std::size_t next() const noexcept { return m_next; }

    // The Question record waiting for its answer, if any.
    [[nodiscard]] const data::EvtStep* question() const;

    // Over the life of the VM: records with an opcode MM6 does not have,
    // jumps to a step the event lacks, runs stopped by kStepLimit.
    [[nodiscard]] std::size_t unknownOps() const noexcept { return m_unknownOps; }
    [[nodiscard]] std::size_t missingSteps() const noexcept { return m_missingSteps; }
    [[nodiscard]] std::size_t stoppedRuns() const noexcept { return m_stoppedRuns; }

private:
    State run();
    // Index in m_event of the first record of step `step`; nullopt if none.
    [[nodiscard]] std::optional<std::size_t> find(std::uint8_t step) const;
    // Moves to step `step`; false (and counted) if the event lacks it.
    bool jump(std::uint8_t step);

    const data::EvtScript* m_script;
    EventHost* m_host;
    std::function<void(const data::EvtStep&)> m_trace;
    std::span<const data::EvtStep> m_event;
    std::size_t m_next = 0;
    std::optional<std::size_t> m_question;
    std::size_t m_unknownOps = 0;
    std::size_t m_missingSteps = 0;
    std::size_t m_stoppedRuns = 0;
};

} // namespace mm6r::game
