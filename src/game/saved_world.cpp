// What the world takes from a save of the original and gives back to it.
#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/people_save.h"
#include "mm6r/game/object_motion.h"
#include "mm6r/game/world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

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
        const auto house = SavedParty::houseOfPlace(i);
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
        if (const auto place = SavedParty::placeOfHouse(house)) {
            saved.restockAt.at(*place) = static_cast<std::int64_t>(due);
        }
    }
    for (const auto& [key, goods] : m_goods) {
        const auto& [house, stock] = key;
        const auto place = SavedParty::placeOfHouse(house);
        if (!place) {
            continue;
        }
        const bool usual = stock == Stock::Usual && *place < SavedParty::kShops;
        const auto shelf = shelfOf(usual ? saved.usualGoods : saved.specialGoods, *place);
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
        bool found = false;
        for (auto& place : m_party.hirelings) {
            if (place && place->name == npc.name) {
                place->npc = npc.number;
                found = true;
                break;
            }
        }
        if (!found) {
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

namespace {

// The velocity of an object in its record, three whole numbers.
constexpr std::size_t kObjectVelocity = 16;
constexpr std::size_t kObjectGlow = 34;
constexpr std::size_t kObjectStart = 88; // where it was made

template <typename T>
void putAt(std::span<std::byte> record, std::size_t at, T value) {
    std::memcpy(record.subspan(at, sizeof(T)).data(), &value, sizeof(T));
}

std::int16_t halfOf(float value) {
    constexpr auto kLeast = static_cast<float>(std::numeric_limits<std::int16_t>::min());
    constexpr auto kMost = static_cast<float>(std::numeric_limits<std::int16_t>::max());
    return static_cast<std::int16_t>(std::lround(std::clamp(value, kLeast, kMost)));
}

} // namespace

Vec3 objectVelocity(std::span<const std::byte> record) {
    std::array<std::int16_t, 3> velocity{};
    std::memcpy(velocity.data(), record.subspan(kObjectVelocity, sizeof(velocity)).data(), sizeof(velocity));
    return {static_cast<float>(velocity[0]), static_cast<float>(velocity[1]),
            static_cast<float>(velocity[2])};
}

World::OpenedChest World::emptyChest(std::uint16_t kind) const {
    constexpr int kGrid = 9; // without rules
    OpenedChest opened{.kind = kind,
                       .columns = m_chestRules ? m_chestRules->columns : kGrid,
                       .rows = m_chestRules ? m_chestRules->rows : kGrid,
                       .gridAt = {},
                       .items = {}};
    if (m_chestRules && kind < m_chestRules->gridAt.size()) {
        const auto& at = m_chestRules->gridAt[kind];
        opened.gridAt = Vec2(static_cast<float>(at[0]), static_cast<float>(at[1]));
    }
    return opened;
}

std::vector<std::size_t> World::cellsOf(const OpenedChest& chest, const rules::CharacterItem& item,
                                        std::size_t cell) const {
    const auto shape = (m_itemShapes ? m_itemShapes(item.number) : std::nullopt).value_or(rules::ItemShape{});
    const int left = static_cast<int>(cell) % chest.columns;
    const int top = static_cast<int>(cell) / chest.columns;
    std::vector<std::size_t> cells;
    for (int y = top; y < std::min(top + shape.rows, chest.rows); ++y) {
        for (int x = left; x < std::min(left + shape.columns, chest.columns); ++x) {
            cells.push_back(static_cast<std::size_t>((y * chest.columns) + x));
        }
    }
    return cells;
}

void World::takeChests(std::span<const data::DlvChest> chests) {
    m_chests.clear();
    m_chestKinds.clear();
    m_chestFlags.clear();
    m_openedChests.clear();
    m_openChest.reset();
    for (const auto& chest : chests) {
        auto& slots = m_chests.emplace_back(data::DlvChest::kSlots);
        for (std::size_t i = 0; i < slots.size(); ++i) {
            slots[i] = rules::importItem(data::chestItem(chest, i));
        }
        m_chestKinds.push_back(chest.type);
        m_chestFlags.push_back(chest.flags);
        if ((chest.flags & data::DlvChest::kLaidOut) == 0) {
            continue;
        }
        auto opened = emptyChest(chest.type);
        const auto cells = static_cast<std::size_t>(opened.columns) * static_cast<std::size_t>(opened.rows);
        for (std::size_t cell = 0; cell < std::min(cells, chest.inventory.size()); ++cell) {
            const auto slot = static_cast<std::size_t>(std::max<std::int16_t>(chest.inventory.at(cell), 0));
            if (slot > 0 && slot <= slots.size() && slots[slot - 1].number > 0) {
                opened.items.push_back({.item = slots[slot - 1], .cell = cell, .slot = slot - 1});
            }
        }
        m_openedChests.emplace(m_chests.size() - 1, std::move(opened));
    }
}

void World::storeChests(std::span<data::DlvChest> chests) const {
    for (std::size_t c = 0; c < std::min(chests.size(), m_chests.size()); ++c) {
        auto& chest = chests[c];
        chest.flags = m_chestFlags[c];
        auto slots = m_chests[c];
        if (const auto found = m_openedChests.find(c); found != m_openedChests.end()) {
            chest.flags |= data::DlvChest::kLaidOut;
            chest.inventory = {};
            const auto& opened = found->second;
            for (const auto& entry : opened.items) {
                if (entry.slot >= slots.size()) {
                    continue;
                }
                slots[entry.slot] = entry.item;
                for (const auto cell : cellsOf(opened, entry.item, entry.cell)) {
                    if (cell < chest.inventory.size()) {
                        chest.inventory.at(cell) =
                            static_cast<std::int16_t>(cell == entry.cell ? static_cast<int>(entry.slot) + 1
                                                                         : -1 - static_cast<int>(entry.cell));
                    }
                }
            }
        }
        for (std::size_t i = 0; i < std::min(slots.size(), data::DlvChest::kSlots); ++i) {
            const auto before = data::chestItem(chest, i);
            data::setChestItem(
                chest, i,
                rules::exportItem(slots[i], before.number == slots[i].number ? before : data::SavedItem{}));
        }
    }
}

void World::storeObjects(std::vector<data::DlvObject>& objects) const {
    objects.clear();
    const auto kinds = m_maps->objects().entries();
    for (const auto& thing : m_ground) {
        data::DlvObject object;
        object.raw = thing.raw;
        std::memcpy(&object.kind, thing.raw.data(), sizeof(object.kind));
        std::memcpy(&object.descriptor, thing.raw.data() + sizeof(object.kind), sizeof(object.descriptor));
        const bool made = object.kind == 0 && object.descriptor == 0;
        if (made) {
            object.kind = thing.kind;
            const auto kind = std::ranges::find(kinds, thing.kind, &data::ObjectDesc::id);
            object.descriptor =
                static_cast<std::uint16_t>(kind != kinds.end() ? kind - kinds.begin() : std::ptrdiff_t{0});
            putAt<std::int16_t>(object.raw, kObjectGlow, 1);
        }
        for (std::size_t i = 0; i < object.position.size(); ++i) {
            const auto axis = static_cast<Vec3::length_type>(i);
            object.position.at(i) = static_cast<std::int32_t>(std::lround(thing.position[axis]));
            putAt(std::span<std::byte>(object.raw), kObjectVelocity + (2 * i),
                  thing.moving ? halfOf(thing.velocity[axis]) : std::int16_t{0});
            if (made) {
                putAt(std::span<std::byte>(object.raw), kObjectStart + (4 * i), object.position.at(i));
            }
        }
        object.sector = static_cast<std::int16_t>(thing.sector);
        object.item = thing.item.number;
        data::setObjectItem(object, rules::exportItem(thing.item, data::objectItem(object)));
        objects.push_back(object);
    }
}

void World::storeMonsters(std::span<data::DlvMonster> monsters) const {
    for (std::size_t i = 0; i < std::min(monsters.size(), m_acts.size()); ++i) {
        auto& monster = monsters[i];
        // Woken it stays so, seen on the map with Wizard Eye (read from the
        // exe: the flag is never cleared).
        monster.seen = monster.seen || m_acts[i].woken;
        // What it was doing is not gone on with: the exe picks anew.
        const auto state = m_acts[i].state;
        if (state == MonsterState::Removed) {
            monster.aiState = static_cast<std::uint16_t>(MonsterState::Removed);
        } else if (monster.hitPoints <= 0) {
            monster.aiState = static_cast<std::uint16_t>(MonsterState::Dead);
        } else {
            monster.aiState = static_cast<std::uint16_t>(MonsterState::Standing);
        }
    }
}

void World::captureMap() {
    const auto store = [this](auto& state) {
        storeMonsters(state.monsters);
        storeObjects(state.objects);
        storeChests(state.chests);
        if (const auto kept = m_mapVariables.find(m_file); kept != m_mapVariables.end()) {
            std::ranges::transform(kept->second, state.eventVariables.begin(),
                                   [](std::uint8_t value) { return static_cast<std::byte>(value); });
        }
    };
    if (auto* map = std::get_if<data::IndoorMapFiles>(&m_map)) {
        store(map->state);
        if (m_doors) {
            m_doors->store(map->state);
        }
    } else if (auto* land = std::get_if<data::OutdoorMapFiles>(&m_map)) {
        store(land->state);
    }
}

void World::fillRecord(data::DlvMonster& monster) const {
    if (!m_spawn) {
        return;
    }
    const auto& spawn = *m_spawn;
    const auto* kind = spawn.kinds != nullptr ? spawn.kinds->byNumber(monster.kind) : nullptr;
    if (kind == nullptr ||
        std::to_integer<std::uint8_t>(monster.raw[rules::kMonsterRecordFrom]) == monster.kind) {
        return;
    }
    constexpr std::size_t kId = 0x76;
    constexpr std::size_t kSpeed = 0x7C;
    constexpr std::size_t kTether = 0x9E;
    constexpr std::int16_t kTetherReach = 0x100;
    const std::span<std::byte> record(monster.raw);
    rules::writeKindRecord(spawn.records, m_actRules.missiles.spellWords, *kind, record);
    putAt(record, kId, static_cast<std::uint16_t>(monster.kind));
    putAt(record, kTether, kTetherReach);
    if (const auto* listed = spawn.list != nullptr ? spawn.list->byId(monster.kind) : nullptr) {
        putAt(record, kSpeed, listed->speed);
    }
}

std::vector<World::MapFile> World::exportMaps() {
    captureMap();
    std::vector<MapFile> files;
    const auto add = [this, &files](const std::string& file, auto state) {
        for (auto& monster : state.monsters) {
            fillRecord(monster);
        }
        const auto times = m_timesMade.find(file);
        const auto day = m_refilledOn.find(file);
        data::putMapMade(state.header, times != m_timesMade.end() ? times->second : 1,
                         static_cast<std::uint32_t>(day != m_refilledOn.end() ? day->second : 1));
        const auto left = m_lastVisits.find(file);
        data::putMapLeftAt(state.time,
                           file == m_file || left == m_lastVisits.end() ? m_clock.ticks() : left->second);
        const auto stem = file.substr(0, file.size() - 4);
        if constexpr (std::is_same_v<decltype(state), data::DlvMap>) {
            if (const auto* seen = seenOutlines(file)) {
                data::putDlvSeenOutlines(state.header, *seen);
            }
            files.push_back({.name = stem + ".dlv", .bytes = data::writeDlv(state)});
        } else {
            if (const auto* seen = explored(file);
                seen != nullptr && std::cmp_equal(seen->cells(), data::kDdmExplorationCells)) {
                data::putDdmExploration(state.header, {.full = seen->grid(ExploredMap::Seen::Fully),
                                                       .partial = seen->grid(ExploredMap::Seen::Partly)});
            }
            // Come back the same day, the original shows the sky named here.
            if (data::mapSky(state.time).empty()) {
                data::putMapSky(state.time, m_firstSky);
            }
            files.push_back({.name = stem + ".ddm", .bytes = data::writeDdm(state)});
        }
    };
    for (const auto& [file, state] : m_keptMaps) {
        if (file != m_file) {
            std::visit([&add, &file](const auto& one) { add(file, one); }, state);
        }
    }
    if (const auto* map = indoor()) {
        add(m_file, map->state);
    } else if (const auto* land = outdoor()) {
        // The fog lying now, where the original reads it.
        auto state = land->state;
        if (m_weather != nullptr) {
            auto fog = data::mapFog(state.time);
            fog.flags &= ~1U;
            if (const auto now = this->fog()) {
                fog = {.flags = fog.flags | 1U, .start = now->start, .end = now->end};
            }
            data::putMapFog(state.time, fog);
        }
        add(m_file, std::move(state));
    }
    return files;
}

} // namespace mm6r::game
