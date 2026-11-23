#include "mm6r/data/evt.h"

#include <algorithm>
#include <array>
#include <format>

namespace mm6r::data {

namespace {

constexpr std::array kOps{
#define MM6R_EVT_OP(opCode, opName, opArgs, opText, opVerified)                                              \
    EvtOpInfo{.op = EvtOp::opName,                                                                           \
              .name = #opName,                                                                               \
              .argBytes = (opArgs),                                                                          \
              .endsWithText = (opText) != 0,                                                                 \
              .verified = (opVerified) != 0},
#include "mm6r/data/evt_opcodes_mm6.inc"
#undef MM6R_EVT_OP
};

// Bytes of a record after its length byte that are not arguments: event id,
// step and opcode.
constexpr std::size_t kHeaderBytes = 4;

std::uint32_t uint32At(const EvtStep& step, std::size_t at) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(step.args[at + i]) << (8U * i);
    }
    return value;
}

} // namespace

std::optional<EvtOpInfo> evtOpInfo(std::uint8_t code) {
    const auto found = std::ranges::find_if(
        kOps, [code](const EvtOpInfo& info) { return static_cast<std::uint8_t>(info.op) == code; });
    if (found == kOps.end()) {
        return std::nullopt;
    }
    return *found;
}

core::Result<EvtScript> EvtScript::parse(std::span<const std::byte> bytes, std::string_view source) {
    EvtScript script;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto length = static_cast<std::size_t>(bytes[offset]);
        if (length < kHeaderBytes || offset + 1 + length > bytes.size()) {
            return core::makeError("a broken script record", std::format("{} at {}", source, offset));
        }
        const auto record = bytes.subspan(offset + 1, length);
        EvtStep step;
        step.event = static_cast<std::uint16_t>(static_cast<unsigned>(record[0]) |
                                                (static_cast<unsigned>(record[1]) << 8U));
        step.step = static_cast<std::uint8_t>(record[2]);
        step.op = static_cast<std::uint8_t>(record[3]);
        step.args.assign(record.begin() + kHeaderBytes, record.end());

        if (script.m_events.empty() || script.m_events.back().event != step.event) {
            if (!script.event(step.event).empty()) {
                return core::makeError("the records of an event are not contiguous",
                                       std::format("{}: event {} at {}", source, step.event, offset));
            }
            script.m_events.push_back({.event = step.event, .first = script.m_steps.size(), .count = 0});
        }
        ++script.m_events.back().count;
        script.m_steps.push_back(std::move(step));
        offset += 1 + length;
    }
    return script;
}

std::vector<std::uint16_t> EvtScript::events() const {
    std::vector<std::uint16_t> ids;
    ids.reserve(m_events.size());
    for (const auto& range : m_events) {
        ids.push_back(range.event);
    }
    return ids;
}

std::span<const EvtStep> EvtScript::event(std::uint16_t id) const {
    const auto found = std::ranges::find(m_events, id, &Range::event);
    if (found == m_events.end()) {
        return {};
    }
    return std::span<const EvtStep>(m_steps).subspan(found->first, found->count);
}

std::optional<EvtTimer> timerOf(const EvtStep& step) {
    constexpr std::size_t kBytes = 10;
    const bool setTimer = step.op == static_cast<std::uint8_t>(EvtOp::SetTimer);
    const bool longTimer = step.op == static_cast<std::uint8_t>(EvtOp::OnLongTimer);
    if ((!setTimer && !longTimer) || step.args.size() < kBytes) {
        return std::nullopt;
    }
    const auto byteAt = [&step](std::size_t at) { return static_cast<std::uint8_t>(step.args[at]); };
    std::uint32_t interval = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        interval |= static_cast<std::uint32_t>(byteAt(6 + i)) << (8U * i);
    }
    return EvtTimer{.yearly = byteAt(0) != 0,
                    .monthly = byteAt(1) != 0,
                    .weekly = byteAt(2) != 0,
                    .hour = byteAt(3),
                    .minute = byteAt(4),
                    .second = byteAt(5),
                    .interval = interval,
                    .longTimer = longTimer};
}

std::optional<EvtNpcTopic> npcTopicOf(const EvtStep& step) {
    constexpr std::size_t kBytes = 9;
    if (step.op != static_cast<std::uint8_t>(EvtOp::SetNpcTopic) || step.args.size() < kBytes) {
        return std::nullopt;
    }
    return EvtNpcTopic{.npc = uint32At(step, 0),
                       .slot = static_cast<std::uint8_t>(step.args[4]),
                       .event = uint32At(step, 5)};
}

std::optional<EvtNpcMove> npcMoveOf(const EvtStep& step) {
    constexpr std::size_t kBytes = 8;
    if (step.op != static_cast<std::uint8_t>(EvtOp::MoveNpc) || step.args.size() < kBytes) {
        return std::nullopt;
    }
    return EvtNpcMove{.npc = uint32At(step, 0), .house = uint32At(step, 4)};
}

std::optional<EvtMoveToMap> moveToMapOf(const EvtStep& step) {
    constexpr std::size_t kNameAt = 26;
    if (step.op != static_cast<std::uint8_t>(EvtOp::MoveToMap) || step.args.size() <= kNameAt) {
        return std::nullopt;
    }
    const auto int32At = [&step](std::size_t at) {
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            value |= static_cast<std::uint32_t>(step.args[at + i]) << (8U * i);
        }
        return static_cast<std::int32_t>(value);
    };
    EvtMoveToMap move;
    move.position = {int32At(0), int32At(4), int32At(8)};
    move.yaw = int32At(12);
    move.pitch = int32At(16);
    move.zSpeed = int32At(20);
    move.entrance = static_cast<std::uint8_t>(step.args[24]);
    move.dialog = static_cast<std::uint8_t>(step.args[25]);
    for (std::size_t i = kNameAt; i < step.args.size() && step.args[i] != std::byte{0}; ++i) {
        move.map += static_cast<char>(step.args[i]);
    }
    if (move.map == "0") {
        move.map.clear();
    }
    return move;
}

std::vector<std::string> parseEvtStrings(std::span<const std::byte> bytes) {
    std::vector<std::string> strings;
    std::string current;
    for (const auto byte : bytes) {
        if (byte == std::byte{0}) {
            strings.push_back(std::move(current));
            current.clear();
        } else {
            current.push_back(static_cast<char>(byte));
        }
    }
    if (!current.empty()) {
        strings.push_back(std::move(current));
    }
    return strings;
}

} // namespace mm6r::data
