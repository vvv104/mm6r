#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/rules/character.h"

#include <array>
#include <cstdint>
#include <optional>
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
    std::int32_t reputation = 0;      // as a save keeps it (data::SavedParty)
    std::int32_t bribes = 0;          // paid to the people of the street (data::SavedParty)
    std::int32_t daysWithoutRest = 0; // since the last Rest & Heal (rules::RestRules)
    // The last town a house was entered in, a MapStats row: where Town
    // Portal takes the party below Master (rules::portalTown; 0 none yet).
    std::int32_t lastTown = 0;
    // The last temple entered: its map and where the party stood, facing, as
    // it went in; where Guardian Angel brings the party back (none yet: the
    // angel does nothing). Not in a save of the original.
    struct TempleDoor {
        std::string map;
        Vec3 at{0.0f};
        float yaw = 0.0f;
    };
    std::optional<TempleDoor> lastTemple;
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

// The party of a save of the original (party.bin, 03), under `rules`.
[[nodiscard]] core::Result<Party> importParty(const data::SavedParty& saved,
                                              const rules::CharacterRules& rules);

} // namespace mm6r::game
