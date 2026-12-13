// What the world takes from a save of the original and gives back to it.
#include "mm6r/data/party_save.h"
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

} // namespace mm6r::game
