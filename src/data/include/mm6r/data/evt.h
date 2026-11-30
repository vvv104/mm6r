#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// The opcodes of MM6 map scripts, from evt_opcodes_mm6.inc.
enum class EvtOp : std::uint8_t {
#define MM6R_EVT_OP(code, name, args, text, verified) name = (code),
#include "mm6r/data/evt_opcodes_mm6.inc"
#undef MM6R_EVT_OP
};

// What the opcode table says about one opcode.
struct EvtOpInfo {
    EvtOp op{};
    std::string_view name;
    std::size_t argBytes = 0;  // fixed arguments
    bool endsWithText = false; // a NUL-terminated name follows them
    bool verified = false;     // meaning checked against the original
};

// The table entry of opcode `code`; nullopt for an opcode MM6 does not have.
[[nodiscard]] std::optional<EvtOpInfo> evtOpInfo(std::uint8_t code);

// One record of a map script.
struct EvtStep {
    std::uint16_t event = 0;
    std::uint8_t step = 0;
    std::uint8_t op = 0;
    std::vector<std::byte> args;
};

// The arguments of a MoveToMap step (03-data-formats.md): i32 x, y, z, yaw
// (2048 to a turn), pitch and vertical speed, u8 the entrance it goes
// through (a house of 2DEvents.txt, "Dungeon Ent" and the like; 0 none), u8
// the kind of its dialog (5 at entrances, 6 at exits, 0 none: assumed), then
// the map's file name, "0" for the map it is on.
struct EvtMoveToMap {
    std::array<std::int32_t, 3> position{};
    std::int32_t yaw = 0;
    std::int32_t pitch = 0;
    std::int32_t zSpeed = 0;
    std::uint8_t entrance = 0;
    std::uint8_t dialog = 0;
    std::string map; // empty for the map it is on
};

// The arguments of `step` if it is a MoveToMap with all of them; nullopt otherwise.
[[nodiscard]] std::optional<EvtMoveToMap> moveToMapOf(const EvtStep& step);

// The arguments of a SetTimer or OnLongTimer step (03-data-formats.md): u8
// flags for once a year, a month and a week, u8 the hour, minute and second
// of the day it goes off at, then u32 an interval in half-minutes of game
// time (0 none). Like OnLoadMap, the step marks where what the timer runs
// starts in its event.
struct EvtTimer {
    bool yearly = false;
    bool monthly = false;
    bool weekly = false;
    std::uint8_t hour = 0;
    std::uint8_t minute = 0;
    std::uint8_t second = 0;
    std::uint32_t interval = 0;
    bool longTimer = false; // OnLongTimer rather than SetTimer
};

// The arguments of `step` if it is a SetTimer or OnLongTimer with all of
// them; nullopt otherwise.
[[nodiscard]] std::optional<EvtTimer> timerOf(const EvtStep& step);

// The variables of Compare, Add, Subtract and Set (their first argument)
// (03-data-formats.md): of the whole party, of the map, and of the character
// the event is for (ForPlayer), as the exe's handlers of the four records
// read and change them (ADR-0013; the party's first taken from what the
// scripts do with them, open-questions.md). Compare passes when the value
// is at least the record's; a bit, a condition or "full" when set.
enum class EvtVariable : std::uint8_t {
    Sex = 1,
    Class = 2,         // its row of Class.txt (Knight 0): Set and Add make it one
    HitPoints = 3,     // Add up to full; Subtract hurts as harm does
    FullHitPoints = 4, // Compare: at full; Add, Set: to full
    SpellPoints = 5,   // Add up to full; Subtract down to 0
    FullSpellPoints = 6,
    ArmorClassBonus = 8,
    LevelBase = 9,
    LevelBonus = 10,
    AgeBonus = 11,
    Awards = 12, // of Awards.txt
    Experience = 13,
    QuestBits = 16, // the bit of Quests.txt the value names
    Inventory = 17, // an item of ITEMS.TXT the party carries
    Hour = 18,      // Compare: it is this one
    DayOfYear = 19, // Compare: it is this one, from 1
    Weekday = 20,   // Compare: it is this one
    Gold = 21,
    RandomGold = 22, // Add: 1 to the value at random
    Food = 23,
    RandomFood = 24, // Add, Subtract, Set: 1 to the value at random
    // The temporary bonuses of the statistics, in the order of the saves.
    MightBonus = 25,
    IntellectBonus = 26,
    PersonalityBonus = 27,
    EnduranceBonus = 28,
    SpeedBonus = 29,
    AccuracyBonus = 30,
    LuckBonus = 31,
    // The base values ("+1 Might permanent").
    MightBase = 32,
    IntellectBase = 33,
    PersonalityBase = 34,
    EnduranceBase = 35,
    SpeedBase = 36,
    AccuracyBase = 37,
    LuckBase = 38,
    // The values with all that raises them.
    Might = 39,
    Intellect = 40,
    Personality = 41,
    Endurance = 42,
    Speed = 43,
    Accuracy = 44,
    Luck = 45,
    FireResistanceBase = 46,
    ElectricityResistanceBase = 47,
    ColdResistanceBase = 48,
    PoisonResistanceBase = 49,
    MagicResistanceBase = 50,
    FireResistanceBonus = 51,
    ElectricityResistanceBonus = 52,
    ColdResistanceBonus = 53,
    PoisonResistanceBonus = 54,
    MagicResistanceBonus = 55,
    // The skills, in the order of the exe: a byte of a save, the level and
    // the mastery's bits (0x40 Expert, 0x80 Master).
    FirstSkill = 56,
    LastSkill = 86,
    // The conditions, in the order of the saves (Cursed ... Eradicated):
    // Add and Set begin one now, Subtract ends it; the next ends them all.
    FirstCondition = 87,
    LastCondition = 103,
    NoConditions = 104,
    // The map's event variables, a byte each (Add stops at 255, Subtract
    // wraps), the first of its 200.
    FirstMapVariable = 105,
    LastMapVariable = 204,
    Autonotes = 205,     // the note of Autonote.txt the value names
    CharacterBits = 213, // a bit of the character the value names (a fountain drunk from)
    Followers = 214,     // the person of NPCdata.txt the value names goes with the party
    Reputation = 215,    // Compare: it is this one, with the hirelings
    // Set, Add: begins counting the days now, Subtract ends it; Compare: so many days passed.
    FirstDayCounter = 216,
    LastDayCounter = 221,
    Flying = 222,       // Compare: the party flies
    Profession = 223,   // Compare: one with the party is of it; Subtract: those go
    CircusPrizes = 224, // Compare: the worth of the circus's prizes carried
    SkillPoints = 225,
    Month = 226, // Compare: it is this one, from 0
};

// The arguments of a SetNpcTopic step: u32 the person (NPCdata.txt), u8
// which of their three topics (0-2), u32 the event that topic becomes (0
// none).
struct EvtNpcTopic {
    std::uint32_t npc = 0;
    std::uint8_t slot = 0;
    std::uint32_t event = 0;
};
[[nodiscard]] std::optional<EvtNpcTopic> npcTopicOf(const EvtStep& step);

// The arguments of a MoveNpc step: u32 the person, u32 the house of
// 2DEvents.txt they are in from now on (0: none, they leave).
struct EvtNpcMove {
    std::uint32_t npc = 0;
    std::uint32_t house = 0;
};
[[nodiscard]] std::optional<EvtNpcMove> npcMoveOf(const EvtStep& step);

// A map script (*.evt in icons.lod, unpacked). Layout: records one after
// another, each u8 length of the rest, u16 event id, u8 step, u8 opcode,
// then the arguments. The records of an event are contiguous; step numbers
// do not have to be unique (the hint of a face shares step 0 with the first
// action). Source: observed on every script of MM6 (03-data-formats.md).
class EvtScript {
public:
    // Fails on a record that runs past the end or is shorter than its
    // header, and on an event whose records are not contiguous. Opcodes are
    // not checked here (see evtOpInfo).
    static core::Result<EvtScript> parse(std::span<const std::byte> bytes, std::string_view source);

    [[nodiscard]] std::span<const EvtStep> steps() const noexcept { return m_steps; }

    // Event ids in the order of the file.
    [[nodiscard]] std::vector<std::uint16_t> events() const;

    // The records of event `id` in file order; empty if there is no such event.
    [[nodiscard]] std::span<const EvtStep> event(std::uint16_t id) const;

private:
    struct Range {
        std::uint16_t event = 0;
        std::size_t first = 0;
        std::size_t count = 0;
    };

    std::vector<EvtStep> m_steps;
    std::vector<Range> m_events;
};

// The strings of a map script (*.str in icons.lod, unpacked): NUL-terminated
// strings one after another, numbered from 0, in Windows-1252.
[[nodiscard]] std::vector<std::string> parseEvtStrings(std::span<const std::byte> bytes);

} // namespace mm6r::data
