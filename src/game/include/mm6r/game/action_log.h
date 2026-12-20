#pragma once

#include "mm6r/core/types.h"
#include "mm6r/game/party_state.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace mm6r::game {

// The log of the actions of a game (the user's design, 08): each thing the
// party does or that is done to it, one entry, from the start of the game,
// kept in the save (save_file.h). Only numbers and names of files: the
// texts are tools/mm6log's, which binds them to the actions by their names.
enum class Action : std::uint8_t {
    NewGame,          // a new game begun
    CharacterCreated, // a character of the new party
    Joined,           // the log begun on a save without one
    CharacterState,   // a character as it was then (after Joined)
    Saved,
    Loaded,
    Map, // the party came onto another map
    EnterHouse,
    Topic, // a topic of someone's talk chosen
    Buy,
    Sell,
    Identify,
    Repair,
    JoinGuild,
    LearnSkill,
    Train,
    QuestTaken,
    QuestDone,
    Award,
    Gold,       // given or taken by an event
    Experience, // likewise
    Reputation, // likewise
    ItemGiven,  // likewise
    ItemTaken,  // likewise
    Hit,        // a character's blow or missile at a monster
    Hurt,       // a character harmed (a monster's blow, a trap, a burst)
    Condition,  // a character fell into a condition
    PickUp,
    Use, // an item used on a character
    Cast,
    Rest,
    Travel,
    Temple,
    Tavern,
    Bank,
    Street,        // begged, threatened or bribed someone in the street
    Food,          // the party's food changed (bought, eaten at rest, given)
    Expired,       // spells on the party or on the characters ended with the time
    Event,         // an event of a map or of global.evt ran (a timer, a floor, a click)
    NewDay,        // the day began anew: the spells of a day, the hirelings' deeds
    MissedRest,    // a day without rest went by
    Drain,         // a spell held up took its caster's spell points
    Fall,          // the party fell from a height
    Drown,         // the party in water without Water Walk
    Worn,          // the worn items did their work (regeneration and the like)
    Conditions,    // hit points too low, or the party all out and one woken
    PartyDied,     // the party died and was brought back
    Special,       // a monster's blow did what it does besides the harm
    MonsterSpells, // the monsters' spells on the party
    ScriptSpells,  // the spells of a map's scripts on the party
    Story,         // the story moved on by itself
    Walked,        // the party walked to the next map, days on the way
    Arrived,       // the party arrived from a journey, healed on the way
    Healed,        // the party healed by a rest, the training
    Woke,          // the party woke up after a rest
    Prison,        // the party was put in prison
    LearnSpell,    // a character learnt a spell from a book
    Bounty,        // a town hall gave a bounty hunt, paid one, or had none
    Mix,           // a character mixed two potions, into one or a burst
};

// One parameter's value: a number, a name, or several numbers.
using ActionValue = std::variant<std::int64_t, std::string, std::vector<std::int64_t>>;
using ActionParams = std::vector<std::pair<std::string, ActionValue>>;

struct ActionInfo {
    Action action;
    std::string_view name; // as the log and tools/mm6log/actions.json name it
    std::vector<std::string_view> params;
};

// Every action, in the order of the enum.
[[nodiscard]] std::span<const ActionInfo> actionInfos();
[[nodiscard]] const ActionInfo& actionInfo(Action action);
[[nodiscard]] std::optional<Action> actionNamed(std::string_view name);

struct ActionEntry {
    Action action = Action::NewGame;
    std::string host{};      // the time on the computer, "2026-12-20 14:03:11"
    std::uint64_t ticks = 0; // the game's (GameClock)
    std::string map{};       // the map's file, in lower case
    Vec3 at{0.0f};           // the party's place
    ActionParams params{};
    // What the action changed of the party (party_state.h): the state the
    // entries before it left made so far, with these, is the party's after
    // it. The first of a log has all of it.
    PartyState changes{};

    friend bool operator==(const ActionEntry&, const ActionEntry&) = default;
};

// The party as the log says it was at the game time `ticks`: the changes
// of its entries up to then, the spells ended by then gone (stateAt).
[[nodiscard]] PartyState stateOfLog(std::span<const ActionEntry> entries, std::int64_t ticks);
// The same of a log as a save keeps it (writeActionLog), read a line at a
// time: none of its entries kept.
[[nodiscard]] PartyState stateOfLogText(std::string_view text, std::int64_t ticks);
// The hash of a log as a save keeps it (64-bit FNV-1a).
[[nodiscard]] std::uint64_t logHash(std::string_view text) noexcept;

// The time on the computer now, as ActionEntry::host keeps it.
[[nodiscard]] std::string hostTime();

class ActionLog {
public:
    [[nodiscard]] std::span<const ActionEntry> entries() const noexcept { return m_entries; }
    void setEntries(std::vector<ActionEntry> entries) { m_entries = std::move(entries); }
    void add(ActionEntry entry) { m_entries.push_back(std::move(entry)); }

private:
    std::vector<ActionEntry> m_entries;
};

// The log as the save keeps it (mm6r-log.jsonl: a JSON object a line) and
// back; a line not as written, or of an action not known, is left out.
[[nodiscard]] std::string writeActionLog(std::span<const ActionEntry> entries);
[[nodiscard]] std::vector<ActionEntry> readActionLog(std::string_view text);

} // namespace mm6r::game
