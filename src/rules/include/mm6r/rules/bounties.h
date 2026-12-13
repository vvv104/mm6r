#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/random.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// The Bounty Hunt of the town halls (08; read from the exe, FUN_004a30b0):
// the `bounties` object of a rules file. Each town hall has a monster of its
// own a month, chosen when it is first asked for.
struct BountyRules {
    std::uint32_t topic = 0;                // npctopic.txt
    std::uint32_t firstHouse = 0;           // 2DEvents.txt: the first town hall
    int kinds = 0;                          // MONSTERS.TXT: one of the kinds 1 to this...
    std::vector<std::pair<int, int>> never; // ...but these, first to last
    int goldPerLevel = 0;                   // of the monster
    std::int32_t award = 0;                 // Awards.txt: how many were collected
    std::size_t huntText = 0;               // npctext.txt: the monster and its gold
    std::size_t paidText = 0;
    std::size_t goneText = 0; // paid already this month
};
inline constexpr std::size_t kBountyHalls = 3;

// What a town hall keeps of its bounty.
struct Bounty {
    std::int64_t until = 0; // a new one from then on (game ticks)
    int kind = 0;           // of MONSTERS.TXT; 0 paid
    bool killed = false;
};

enum class BountyAnswer : std::uint8_t { Hunt, Paid, Gone };

[[nodiscard]] core::Result<BountyRules> parseBounties(std::string_view json, std::string_view source);

// A town hall asked for its `bounty` at `now`, with months of `month` ticks,
// and the kind it speaks of (0: none). One killed is paid, and is gone till
// the next month.
std::pair<BountyAnswer, int> askBounty(const BountyRules& rules, Bounty& bounty, std::int64_t now,
                                       std::int64_t month, const Random& random);

} // namespace mm6r::rules
