#include "mm6r/game/party_state.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <utility>

namespace mm6r::game {

namespace {

class StateWriter {
public:
    explicit StateWriter(PartyState& state) : m_state(state) {}

    void put(const std::string& name, std::int64_t value) {
        if (value != 0) {
            m_state[name] = value;
        }
    }

    void putBuff(const std::string& prefix, const rules::Buff& buff) {
        if (!buff.active()) {
            return;
        }
        put(prefix + "expires", buff.expires);
        put(prefix + "power", buff.power);
        put(prefix + "mastery", buff.mastery);
        put(prefix + "caster", buff.caster);
        put(prefix + "free", buff.free ? 1 : 0);
    }

    void putItem(const std::string& prefix, const rules::CharacterItem& item) {
        put(prefix + "number", item.number);
        put(prefix + "bonus", item.bonus);
        put(prefix + "bonusStrength", item.bonusStrength);
        put(prefix + "special", item.special);
        put(prefix + "charges", item.charges);
        put(prefix + "flags", item.flags);
        put(prefix + "maxCharges", item.maxCharges);
    }

    template <typename Array>
    void putEach(const std::string& prefix, const Array& values) {
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (const auto value = static_cast<std::int64_t>(values[i]); value != 0) {
                put(std::format("{}{}", prefix, i), value);
            }
        }
    }

private:
    PartyState& m_state;
};

void putCharacter(StateWriter& out, const std::string& c, const rules::Character& character) {
    out.put(c + "face", character.face);
    out.put(c + "class", static_cast<std::int64_t>(character.classLine));
    out.put(c + "tier", character.tier);
    out.putEach(c + "stat.", character.statistics);
    out.putEach(c + "statBonus.", character.statisticBonuses);
    out.put(c + "level", character.level);
    out.put(c + "levelBonus", character.levelBonus);
    out.put(c + "armorClassBonus", character.armorClassBonus);
    out.put(c + "ageBonus", character.ageBonus);
    out.put(c + "experience", character.experience);
    out.put(c + "birthYear", character.birthYear);
    out.put(c + "skillPoints", character.skillPoints);
    for (std::size_t s = 0; s < character.skills.size(); ++s) {
        out.put(std::format("{}skill.{}.level", c, s), character.skills[s].level);
        out.put(std::format("{}skill.{}.mastery", c, s),
                static_cast<std::int64_t>(character.skills[s].mastery));
    }
    out.putEach(c + "spell.", character.spells);
    out.put(c + "quickSpell", character.quickSpell);
    out.put(c + "attackSpell", character.attackSpell);
    for (const auto& [spell, casts] : character.castsToday) {
        out.put(std::format("{}castsToday.{}", c, spell), casts);
    }
    for (std::size_t award = 0; award < character.awards.size() * 8; ++award) {
        if (character.hasAward(award)) {
            out.put(std::format("{}award.{}", c, award), 1);
        }
    }
    // Each item by where it is: worn in a slot, or in the bag by its first cell.
    for (std::size_t k = 0; k < character.items.size(); ++k) {
        const auto& item = character.items[k];
        if (item.number == 0) {
            continue;
        }
        const auto index = static_cast<std::int32_t>(k + 1);
        std::string where;
        if (const auto worn = std::ranges::find(character.equipment, index);
            worn != character.equipment.end()) {
            where = std::format("{}worn.{}.", c, worn - character.equipment.begin());
        } else if (const auto cell = std::ranges::find(character.inventory, index);
                   cell != character.inventory.end()) {
            where = std::format("{}bag.{}.", c, cell - character.inventory.begin());
        } else {
            where = std::format("{}loose.{}.", c, k);
        }
        out.putItem(where, item);
    }
    out.putEach(c + "resistance.", character.resistances);
    out.putEach(c + "resistanceBonus.", character.resistanceBonuses);
    out.putEach(c + "condition.", character.conditions);
    for (std::size_t b = 0; b < character.buffs.size(); ++b) {
        out.putBuff(std::format("{}buff.{}.", c, b), character.buffs[b]);
    }
    for (const auto bit : character.eventBits) {
        out.put(std::format("{}eventBit.{}", c, bit), 1);
    }
    out.putEach(c + "essence.", character.essences);
    out.put(c + "hp", character.hitPoints);
    out.put(c + "sp", character.spellPoints);
    for (std::size_t b = 0; b < character.beacons.size(); ++b) {
        if (const auto& beacon = character.beacons[b]) {
            out.put(std::format("{}beacon.{}.expires", c, b), beacon->expires);
        }
    }
}

// Whether `name` is a field of a spell ("buff.<n>.<field>" or
// "c<n>.buff.<n>.<field>"); its prefix up to the field then.
std::string_view buffPrefix(std::string_view name) {
    std::size_t at = 0;
    if (name.starts_with('c')) {
        at = name.find('.');
        if (at == std::string_view::npos) {
            return {};
        }
        ++at;
    }
    if (name.substr(at).starts_with("buff.")) {
        const auto field = name.rfind('.');
        return name.substr(0, field + 1);
    }
    return {};
}

} // namespace

PartyState partyState(const Party& party, const std::set<std::int32_t>& questBits,
                      const std::set<std::int32_t>& autonotes) {
    PartyState state;
    StateWriter out(state);
    out.put("gold", party.gold);
    out.put("bank", party.bankGold);
    out.put("food", party.food);
    out.put("reputation", party.reputation);
    out.put("bribes", party.bribes);
    out.put("pilgrimage", party.pilgrimage);
    for (std::size_t b = 0; b < party.bounties.size(); ++b) {
        out.put(std::format("bounty.{}.until", b), party.bounties[b].until);
        out.put(std::format("bounty.{}.kind", b), party.bounties[b].kind);
        out.put(std::format("bounty.{}.killed", b), party.bounties[b].killed ? 1 : 0);
    }
    out.put("bountiesCollected", party.bountiesCollected);
    out.put("deaths", party.deaths);
    out.put("prisonTerms", party.prisonTerms);
    out.putEach("arenaWins.", party.arenaWins);
    out.put("daysWithoutRest", party.daysWithoutRest);
    out.put("lastTown", party.lastTown);
    out.putEach("artifactsFound.", party.artifactsFound);
    out.putEach("tavernDrinks.", party.tavernDrinks);
    out.putEach("tavernTips.", party.tavernTips);
    for (std::size_t h = 0; h < party.hirelings.size(); ++h) {
        if (const auto& hired = party.hirelings[h]) {
            out.put(std::format("hireling.{}.npc", h), hired->npc);
            out.put(std::format("hireling.{}.profession", h), hired->profession);
            out.put(std::format("hireling.{}.picture", h), hired->picture);
            out.put(std::format("hireling.{}.acted", h), hired->acted ? 1 : 0);
        }
    }
    for (const auto follower : party.followers) {
        out.put(std::format("follower.{}", follower), 1);
    }
    out.putEach("dayCounter.", party.dayCounters);
    for (std::size_t b = 0; b < party.buffs.size(); ++b) {
        out.putBuff(std::format("buff.{}.", b), party.buffs[b]);
    }
    for (const auto bit : questBits) {
        out.put(std::format("quest.{}", bit), 1);
    }
    for (const auto note : autonotes) {
        out.put(std::format("autonote.{}", note), 1);
    }
    for (std::size_t n = 0; n < party.characters.size(); ++n) {
        putCharacter(out, std::format("c{}.", n), party.characters[n]);
    }
    return state;
}

PartyState stateChanges(const PartyState& before, const PartyState& after) {
    PartyState changes;
    for (const auto& [name, value] : before) {
        if (!after.contains(name)) {
            changes[name] = 0;
        }
    }
    for (const auto& [name, value] : after) {
        if (const auto was = before.find(name); was == before.end() || was->second != value) {
            changes[name] = value;
        }
    }
    return changes;
}

void applyChanges(PartyState& state, const PartyState& changes) {
    for (const auto& [name, value] : changes) {
        if (value == 0) {
            state.erase(name);
        } else {
            state[name] = value;
        }
    }
}

PartyState stateAt(PartyState state, std::int64_t ticks) {
    std::set<std::string> ended;
    for (const auto& [name, value] : state) {
        const auto prefix = buffPrefix(name);
        if (!prefix.empty() && name.ends_with(".expires") && value < ticks) {
            ended.emplace(prefix);
        }
    }
    std::erase_if(state, [&ended](const auto& entry) {
        const auto prefix = buffPrefix(entry.first);
        return !prefix.empty() && ended.contains(std::string(prefix));
    });
    return state;
}

std::vector<std::string> stateMismatches(const PartyState& expected, const PartyState& actual) {
    std::vector<std::string> said;
    for (const auto& [name, value] : stateChanges(expected, actual)) {
        const auto was = expected.find(name);
        said.push_back(std::format("{}: {} -> {}", name, was != expected.end() ? was->second : 0, value));
    }
    return said;
}

} // namespace mm6r::game
