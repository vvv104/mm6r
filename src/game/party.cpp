#include "mm6r/game/party.h"

#include "mm6r/data/party_save.h"
#include "mm6r/rules/classes.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace mm6r::game {

namespace {

constexpr float kSavedTurn = 2048.0f; // the units of a turn in a save

} // namespace

void importBeacons(Party& party, const data::SavedParty& saved, std::span<const std::string> maps,
                   const BeaconPicture& picture) {
    for (std::size_t i = 0; i < party.characters.size(); ++i) {
        for (std::size_t slot = 0; slot < rules::Character::kBeacons; ++slot) {
            auto& ours = party.characters.at(i).beacons.at(slot);
            const auto& theirs = saved.characters.at(i).beacons.at(slot);
            ours.reset();
            if (theirs.expires == 0 || theirs.map < 0 || std::cmp_greater_equal(theirs.map, maps.size())) {
                continue;
            }
            ours = rules::Character::Beacon{
                .expires = theirs.expires,
                .map = maps[static_cast<std::size_t>(theirs.map)],
                .at = {static_cast<float>(theirs.position[0]), static_cast<float>(theirs.position[1]),
                       static_cast<float>(theirs.position[2])},
                .yaw = static_cast<float>(theirs.yaw) * 2.0f * std::numbers::pi_v<float> / kSavedTurn,
                .picture = picture ? picture(i, slot) : core::Image{}};
        }
    }
}

void exportBeacons(const Party& party, std::span<const std::string> maps, data::SavedParty& saved) {
    for (std::size_t i = 0; i < party.characters.size(); ++i) {
        for (std::size_t slot = 0; slot < rules::Character::kBeacons; ++slot) {
            const auto& ours = party.characters.at(i).beacons.at(slot);
            auto& theirs = saved.characters.at(i).beacons.at(slot);
            if (!ours) {
                // Of none set, what stands there stays as it was.
                theirs = theirs.expires == 0 ? theirs : data::SavedBeacon{};
                continue;
            }
            const auto map = std::ranges::find(maps, ours->map);
            if (map == maps.end()) {
                // Of none set, what stands there stays as it was.
                theirs = theirs.expires == 0 ? theirs : data::SavedBeacon{};
                continue;
            }
            // The one that was there keeps what we do not know of it.
            if (theirs.expires != ours->expires) {
                theirs = {};
            }
            theirs.expires = ours->expires;
            for (std::size_t axis = 0; axis < theirs.position.size(); ++axis) {
                theirs.position.at(axis) = static_cast<std::int32_t>(std::lround(ours->at.at(axis)));
            }
            const auto turns = ours->yaw / (2.0f * std::numbers::pi_v<float>);
            theirs.yaw = static_cast<std::int16_t>(std::lround((turns - std::floor(turns)) * kSavedTurn) %
                                                   static_cast<long>(kSavedTurn));
            theirs.map = static_cast<std::int16_t>(map - maps.begin());
        }
    }
}

core::Result<Party> importParty(const data::SavedParty& saved, const rules::CharacterRules& rules) {
    Party party;
    party.gold = saved.gold;
    party.bankGold = saved.bankGold;
    party.food = saved.food;
    party.reputation = saved.reputation;
    party.bribes = saved.bribes;
    party.pilgrimage = saved.pilgrimage;
    for (std::size_t i = 0; i < party.bounties.size(); ++i) {
        const auto& bounty = saved.bounties.at(i);
        party.bounties.at(i) = {.until = bounty.until, .kind = bounty.kind, .killed = bounty.killed};
    }
    party.bountiesCollected = saved.bountiesCollected;
    party.deaths = saved.deaths;
    party.prisonTerms = saved.prisonTerms;
    party.arenaWins = saved.arenaWins;
    party.lastTown = saved.lastTown;
    party.daysWithoutRest = saved.daysWithoutRest;
    party.artifactsFound = saved.artifactsFound;
    party.tavernDrinks = saved.tavernDrinks;
    party.tavernTips = saved.tavernTips;
    for (std::size_t i = 0; i < party.dayCounters.size(); ++i) {
        party.dayCounters.at(i) =
            static_cast<std::uint64_t>(std::max<std::int64_t>(0, saved.dayCounters.at(i)));
    }
    for (std::size_t i = 0; i < party.buffs.size(); ++i) {
        const auto& buff = saved.buffs.at(i);
        party.buffs.at(i) = {.expires = buff.expires,
                             .power = buff.power,
                             .mastery = buff.mastery,
                             .caster = buff.caster,
                             .free = (buff.flags & 1U) != 0};
    }
    for (std::size_t i = 0; i < party.hirelings.size(); ++i) {
        if (const auto& hired = saved.hirelings.at(i)) {
            party.hirelings.at(i) = Hireling{.name = hired->name,
                                             .picture = hired->picture,
                                             .profession = hired->profession,
                                             .npc = 0,
                                             .acted = hired->acted};
        }
    }
    for (std::size_t i = 0; i < party.characters.size(); ++i) {
        auto character = rules::importCharacter(saved.characters[i], rules);
        if (!character) {
            return character.error();
        }
        party.characters[i] = std::move(character).value();
    }
    return party;
}

core::Result<data::SavedParty> exportParty(const Party& party, const rules::CharacterRules& rules,
                                           const data::SavedParty& before) {
    // The gold of a save is an i32.
    const auto gold = [](std::int64_t amount) {
        return static_cast<std::int32_t>(
            std::clamp<std::int64_t>(amount, 0, std::numeric_limits<std::int32_t>::max()));
    };
    auto saved = before;
    saved.gold = gold(party.gold);
    saved.bankGold = gold(party.bankGold);
    saved.food = party.food;
    saved.reputation = party.reputation;
    saved.bribes = party.bribes;
    saved.pilgrimage = party.pilgrimage;
    for (std::size_t i = 0; i < saved.bounties.size(); ++i) {
        const auto& bounty = party.bounties.at(i);
        saved.bounties.at(i) = {
            .until = bounty.until, .kind = static_cast<std::uint8_t>(bounty.kind), .killed = bounty.killed};
    }
    saved.bountiesCollected = party.bountiesCollected;
    saved.deaths = party.deaths;
    saved.prisonTerms = party.prisonTerms;
    saved.arenaWins = party.arenaWins;
    saved.lastTown = party.lastTown;
    saved.daysWithoutRest = party.daysWithoutRest;
    saved.artifactsFound = party.artifactsFound;
    saved.tavernDrinks = party.tavernDrinks;
    saved.tavernTips = party.tavernTips;
    for (std::size_t i = 0; i < saved.dayCounters.size(); ++i) {
        saved.dayCounters.at(i) = static_cast<std::int64_t>(party.dayCounters.at(i));
    }
    for (std::size_t i = 0; i < saved.buffs.size(); ++i) {
        saved.buffs.at(i) = rules::exportBuff(party.buffs.at(i), before.buffs.at(i));
    }
    for (std::size_t i = 0; i < saved.hirelings.size(); ++i) {
        const auto& hired = party.hirelings.at(i);
        if (!hired) {
            saved.hirelings.at(i).reset();
            continue;
        }
        constexpr std::uint32_t kWithParty = 0x80;
        auto& one = saved.hirelings.at(i);
        const std::uint32_t flags = one ? one->flags : 0;
        one = data::SavedHireling{.name = hired->name,
                                  .picture = hired->picture,
                                  .flags = flags | kWithParty,
                                  .profession = hired->profession,
                                  .acted = hired->acted};
    }
    for (std::size_t i = 0; i < saved.characters.size(); ++i) {
        auto character = rules::exportCharacter(party.characters.at(i), rules, before.characters.at(i));
        if (!character) {
            return character.error();
        }
        saved.characters.at(i) = std::move(character).value();
    }
    return saved;
}

} // namespace mm6r::game
