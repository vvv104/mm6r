#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/rules/arena.h"
#include "mm6r/rules/bounties.h"
#include "mm6r/rules/character.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

namespace mm6r::data {
struct SavedParty;
} // namespace mm6r::data

namespace mm6r::rules {
struct CharacterRules;
} // namespace mm6r::rules

namespace mm6r::game {

// One the party has hired (08): a person of NPCdata.txt (`npc`) or of the
// street (`npc` 0), with their name, portrait (NPC<picture> of icons.lod)
// and profession (npcprof.txt).
struct Hireling {
    std::string name;
    std::uint32_t picture = 0;
    std::uint32_t profession = 0;
    std::uint32_t npc = 0;
    bool acted = false; // did today what they do once a day (rules::HirelingAction)
};

// The party (08): its four characters and what they share; at most two
// hirelings (read from the exe: two places in the party).
struct Party {
    std::array<rules::Character, 4> characters{};
    std::int64_t gold = 0;
    std::int64_t bankGold = 0;
    std::int32_t food = 0;
    std::int32_t reputation = 0; // as a save keeps it (data::SavedParty)
    std::int32_t bribes = 0;     // paid to the people of the street (data::SavedParty)
    std::int64_t pilgrimage = 0; // a new one from then on (GameClock ticks; data::SavedParty)
    std::array<rules::Bounty, rules::kBountyHalls> bounties{}; // of the town halls, in their order
    std::int32_t bountiesCollected = 0;
    std::int32_t deaths = 0;                                   // how many times it died (data::SavedParty)
    std::int32_t prisonTerms = 0;                              // how many times it was in prison (likewise)
    std::array<std::uint8_t, rules::kArenaLevels> arenaWins{}; // of each level (likewise)
    std::int32_t daysWithoutRest = 0; // since the last Rest & Heal (rules::RestRules)
    // The last town a house was entered in, a MapStats row: where Town
    // Portal takes the party below Master (rules::portalTown; 0 none yet).
    std::int32_t lastTown = 0;
    std::array<std::uint8_t, 30> artifactsFound{};
    std::array<std::uint8_t, 3> tavernDrinks{}; // data::SavedParty
    std::array<std::uint8_t, 21> tavernTips{};  // data::SavedParty
    std::array<std::optional<Hireling>, 2> hirelings{};
    // Those of NPCdata.txt events put with the party (the prince, a child
    // found), besides its hirelings.
    std::vector<std::uint32_t> followers;
    std::array<std::uint64_t, 6> dayCounters{}; // when each began (GameClock ticks); 0 not counting
    rules::Buffs buffs{}; // the spells on the party, by the slots of rules::BuffRules::party
};

// `party` as party.bin of a save of the original keeps it, the other way
// round from importParty, over `before`, that of the save it came from (an
// empty one for a party made here): what the party does not know stays, the
// place, the time and the notes among it (the world's). Fails as
// rules::exportCharacter does.
[[nodiscard]] core::Result<data::SavedParty>
exportParty(const Party& party, const rules::CharacterRules& rules, const data::SavedParty& before);

// The Lloyd's Beacons of the characters, which a save keeps by the places
// of their maps in `maps` (MapSource::mapFiles): read from `saved` with the
// picture `picture` finds of each (by character and slot, from 0), and
// written to it. One of a map not in `maps` is none.
using BeaconPicture = std::function<core::Image(std::size_t character, std::size_t slot)>;
void importBeacons(Party& party, const data::SavedParty& saved, std::span<const std::string> maps,
                   const BeaconPicture& picture);
void exportBeacons(const Party& party, std::span<const std::string> maps, data::SavedParty& saved);

// The party of a save of the original (party.bin, 03), under `rules`.
[[nodiscard]] core::Result<Party> importParty(const data::SavedParty& saved,
                                              const rules::CharacterRules& rules);

} // namespace mm6r::game
