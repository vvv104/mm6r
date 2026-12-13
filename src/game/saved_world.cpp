// What the world takes from a save of the original and gives back to it.
#include "mm6r/data/party_save.h"
#include "mm6r/data/people_save.h"
#include "mm6r/game/world.h"

#include <algorithm>
#include <iterator>
#include <span>

namespace mm6r::game {

namespace {

using data::SavedParty;

// The places of `house`'s goods in `goods` (a SavedParty's of either kind).
template <typename Goods>
auto shelfOf(Goods& goods, std::size_t house) {
    return std::span(goods).subspan(house * SavedParty::kShelf, SavedParty::kShelf);
}

} // namespace

void World::importGoods(const SavedParty& saved) {
    m_goods.clear();
    m_restockAt.clear();
    const auto take = [this](std::uint32_t house, Stock stock, std::span<const data::SavedItem> shelf) {
        auto& goods = m_goods[std::pair{house, stock}];
        std::ranges::transform(shelf, std::back_inserter(goods), rules::importItem);
    };
    for (std::size_t i = 0; i < saved.restockAt.size(); ++i) {
        if (saved.restockAt.at(i) <= 0) {
            continue;
        }
        const auto house = static_cast<std::uint32_t>(i);
        m_restockAt[house] = static_cast<std::uint64_t>(saved.restockAt.at(i));
        if (i < SavedParty::kShops) {
            take(house, Stock::Usual, shelfOf(saved.usualGoods, i));
            take(house, Stock::Special, shelfOf(saved.specialGoods, i));
        } else {
            // A guild's books.
            take(house, Stock::Usual, shelfOf(saved.specialGoods, i));
        }
    }
}

void World::exportGoods(SavedParty& saved) const {
    for (const auto& [house, due] : m_restockAt) {
        if (house < saved.restockAt.size()) {
            saved.restockAt.at(house) = static_cast<std::int64_t>(due);
        }
    }
    for (const auto& [key, goods] : m_goods) {
        const auto& [house, stock] = key;
        if (house >= SavedParty::kTradingHouses) {
            continue;
        }
        const bool usual = stock == Stock::Usual && house < SavedParty::kShops;
        const auto shelf = shelfOf(usual ? saved.usualGoods : saved.specialGoods, house);
        for (std::size_t i = 0; i < shelf.size(); ++i) {
            const auto item = i < goods.size() ? goods[i] : rules::CharacterItem{};
            shelf[i] = rules::exportItem(item, shelf[i].number == item.number ? shelf[i] : data::SavedItem{});
        }
    }
}

void World::importPeople(std::span<const data::SavedPerson> people) {
    m_npcHouses.clear();
    m_npcTopics.clear();
    m_npcNews.clear();
    m_party.followers.clear();
    for (const auto& npc : m_maps->npcs().npcs()) {
        if (npc.number >= people.size()) {
            continue;
        }
        const auto& person = people[npc.number];
        if (person.house != npc.house) {
            m_npcHouses[npc.number] = person.house;
        }
        if (person.topics != npc.events) {
            m_npcTopics[npc.number] = person.topics;
        }
        if (person.newsItem != 0) {
            m_npcNews[npc.number] = person.newsItem;
        }
        if ((person.flags & data::SavedPerson::kWithParty) == 0) {
            continue;
        }
        const auto hired = std::ranges::find_if(
            m_party.hirelings, [&npc](const auto& place) { return place && place->name == npc.name; });
        if (hired != m_party.hirelings.end()) {
            (*hired)->npc = npc.number;
        } else {
            m_party.followers.push_back(npc.number);
        }
    }
}

void World::exportPeople(std::span<data::SavedPerson> people) const {
    for (const auto& npc : m_maps->npcs().npcs()) {
        if (npc.number >= people.size()) {
            continue;
        }
        auto& person = people[npc.number];
        const auto moved = m_npcHouses.find(npc.number);
        person.house = moved != m_npcHouses.end() ? moved->second : npc.house;
        person.topics = topicsOf(npc);
        person.newsItem = static_cast<std::uint32_t>(newsOf(npc).value_or(0));
        person.flags &= ~data::SavedPerson::kWithParty;
        if (isHired(npc)) {
            person.flags |= data::SavedPerson::kWithParty;
        }
    }
}

} // namespace mm6r::game
