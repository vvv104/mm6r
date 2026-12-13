#include "mm6r/game/party.h"

#include "mm6r/data/party_save.h"
#include "mm6r/rules/classes.h"

#include <utility>

namespace mm6r::game {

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
    party.lastTown = saved.lastTown;
    party.daysWithoutRest = saved.daysWithoutRest;
    party.artifactsFound = saved.artifactsFound;
    party.tavernDrinks = saved.tavernDrinks;
    party.tavernTips = saved.tavernTips;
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

} // namespace mm6r::game
