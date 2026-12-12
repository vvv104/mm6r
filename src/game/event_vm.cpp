#include "mm6r/game/event_vm.h"

#include <array>
#include <vector>

namespace mm6r::game {

using data::EvtOp;
using data::EvtStep;

namespace {

std::int32_t int32At(const EvtStep& step, std::size_t offset) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(step.args[offset + i]) << (8U * i);
    }
    return static_cast<std::int32_t>(value);
}

std::uint8_t byteAt(const EvtStep& step, std::size_t offset) {
    return static_cast<std::uint8_t>(step.args[offset]);
}

// Whether the record has the argument size of its opcode; the VM leaves
// a malformed record to the host rather than read past its arguments.
bool wellFormed(const EvtStep& step) {
    const auto info = data::evtOpInfo(step.op);
    if (!info) {
        return false;
    }
    return info->endsWithText ? step.args.size() > info->argBytes : step.args.size() == info->argBytes;
}

// Records that only describe their event (its hint, its triggers).
bool describesEvent(EvtOp op) {
    switch (op) {
    case EvtOp::Hint:
    case EvtOp::MazeInfo:
    case EvtOp::OnLoadMap:
    case EvtOp::OnLongTimer:
    case EvtOp::SetTimer:
        return true;
    default:
        return false;
    }
}

} // namespace

EventVM::EventVM(const data::EvtScript& script, EventHost& host) : m_script(&script), m_host(&host) {}

EventVM::State EventVM::start(std::uint16_t event, std::size_t first) {
    m_event = m_script->event(event);
    m_next = first;
    m_question.reset();
    return run();
}

EventVM::State EventVM::answer(bool right) {
    if (!m_question) {
        return State::Finished;
    }
    const EvtStep& asked = m_event[*m_question];
    m_question.reset();
    if (right && !jump(byteAt(asked, 12))) {
        return State::Finished;
    }
    return run();
}

const EvtStep* EventVM::question() const {
    return m_question ? &m_event[*m_question] : nullptr;
}

std::optional<std::size_t> EventVM::find(std::uint8_t step) const {
    for (std::size_t i = 0; i < m_event.size(); ++i) {
        if (m_event[i].step == step) {
            return i;
        }
    }
    return std::nullopt;
}

bool EventVM::jump(std::uint8_t step) {
    const auto target = find(step);
    if (!target) {
        ++m_missingSteps;
        return false;
    }
    m_next = *target;
    return true;
}

EventVM::State EventVM::run() {
    for (std::size_t count = 0; m_next < m_event.size(); ++count) {
        if (count == kStepLimit) {
            ++m_stoppedRuns;
            return State::Finished;
        }
        const std::size_t index = m_next++;
        const EvtStep& step = m_event[index];
        if (m_trace) {
            m_trace(step);
        }
        if (!data::evtOpInfo(step.op)) {
            ++m_unknownOps;
            continue;
        }
        if (!wellFormed(step)) {
            m_host->perform(step);
            if (m_host->waits()) {
                return State::Waiting;
            }
            continue;
        }
        const auto op = static_cast<EvtOp>(step.op);
        if (describesEvent(op) || m_host->skips(step)) {
            continue;
        }
        switch (op) {
        case EvtOp::Exit:
            return State::Finished;
        case EvtOp::GoTo:
            if (!jump(byteAt(step, 0))) {
                return State::Finished;
            }
            break;
        case EvtOp::Compare:
            if (m_host->compare(byteAt(step, 0), int32At(step, 1)) && !jump(byteAt(step, 5))) {
                return State::Finished;
            }
            break;
        case EvtOp::CheckSkill:
            if (m_host->hasSkill(byteAt(step, 0), byteAt(step, 1), int32At(step, 2)) &&
                !jump(byteAt(step, 6))) {
                return State::Finished;
            }
            break;
        case EvtOp::RandomGoTo: {
            std::vector<std::uint8_t> steps;
            for (std::size_t i = 0; i < step.args.size(); ++i) {
                if (byteAt(step, i) != 0) {
                    steps.push_back(byteAt(step, i));
                }
            }
            if (!steps.empty() && !jump(steps[m_host->random(steps.size()) % steps.size()])) {
                return State::Finished;
            }
            break;
        }
        case EvtOp::Question:
            m_question = index;
            return State::Question;
        case EvtOp::Add:
        case EvtOp::Subtract:
        case EvtOp::Set: {
            auto how = EventHost::Change::Set;
            if (op == EvtOp::Add) {
                how = EventHost::Change::Add;
            } else if (op == EvtOp::Subtract) {
                how = EventHost::Change::Subtract;
            }
            m_host->change(byteAt(step, 0), how, int32At(step, 1));
            if (m_host->stops()) {
                return State::Finished;
            }
            break;
        }
        case EvtOp::ForPlayer:
            m_host->choosePlayer(byteAt(step, 0));
            break;
        default:
            m_host->perform(step);
            if (m_host->waits()) {
                return State::Waiting;
            }
            break;
        }
    }
    return State::Finished;
}

} // namespace mm6r::game
