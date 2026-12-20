#pragma once

#include "mm6r/core/result.h"
#include "mm6r/game/action_log.h"

#include <functional>
#include <iosfwd>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace mm6r::tools {

// The text of each action, by its name (actionInfo), as actions.json keeps
// them: "{param}" is put in place of the value of that parameter.
using ActionTexts = std::map<std::string, std::string, std::less<>>;

[[nodiscard]] core::Result<ActionTexts> parseActionTexts(std::string_view json, std::string_view source);

// The parameters a text names ("{item}"), in their order.
[[nodiscard]] std::vector<std::string> namedParams(std::string_view text);

// How a value of a parameter reads: the name of the item, house, spell, ...
// it is the number of; the number itself where none is known.
using ValueNamer = std::function<std::string(std::string_view param, const game::ActionValue& value)>;

// `text` with each "{param}" in place: the value named (`namer`), "?" for a
// parameter the entry does not have.
[[nodiscard]] std::string fillText(std::string_view text, const game::ActionParams& params,
                                   const ValueNamer& namer);

// The game time `ticks` as "day D HH:MM", the first day 1.
[[nodiscard]] std::string gameTime(std::uint64_t ticks);

// Exit codes.
inline constexpr int kLogOk = 0;
inline constexpr int kLogFailure = 1;
inline constexpr int kLogUsage = 2;

// Runs mm6log; `args` without the program's name.
//
//   mm6log [--data=<game dir>] [--texts=<actions.json>] <save.mm6>
//       the log of the save as text, an entry a line: the time on the
//       computer, the game's, the map, what was done
//   mm6log --state[=<ticks>] [...] <save.mm6>
//       the party as the log has it at the game time (the last entry's by
//       default): a name and its number a line (game/party_state.h)
//
// The game dir (or MM6R_DATA_PATH) names the items, houses, spells and
// monsters; without it their numbers are shown.
int runLog(std::span<const std::string_view> args, std::ostream& out, std::ostream& err);

} // namespace mm6r::tools
