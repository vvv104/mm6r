#include "mm6r/data/npc_table.h"

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kNameColumn = 1;
constexpr std::size_t kPictureColumn = 2;
constexpr std::size_t kHouseColumn = 6;
constexpr std::size_t kProfessionColumn = 7;
constexpr std::size_t kFirstEventColumn = 10;

std::uint32_t unsignedCell(const TabTable& table, std::size_t row, std::size_t column) {
    const auto value = cellNumber(table.cell(row, column));
    return value && *value > 0 ? static_cast<std::uint32_t>(*value) : 0;
}

} // namespace

NpcTable NpcTable::parse(const TabTable& table) {
    NpcTable npcs;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto number = cellNumber(table.cell(r, kNumberColumn));
        if (!number || *number < 0) {
            continue;
        }
        Npc npc;
        npc.number = static_cast<std::uint32_t>(*number);
        npc.name = std::string(table.cell(r, kNameColumn));
        npc.picture = unsignedCell(table, r, kPictureColumn);
        npc.house = unsignedCell(table, r, kHouseColumn);
        npc.profession = unsignedCell(table, r, kProfessionColumn);
        for (std::size_t e = 0; e < npc.events.size(); ++e) {
            npc.events[e] = unsignedCell(table, r, kFirstEventColumn + e);
        }
        npcs.m_npcs.push_back(std::move(npc));
    }
    return npcs;
}

std::vector<const Npc*> NpcTable::inHouse(std::uint32_t house) const {
    std::vector<const Npc*> people;
    for (const Npc& npc : m_npcs) {
        if (house != 0 && npc.house == house) {
            people.push_back(&npc);
        }
    }
    return people;
}

const Npc* NpcTable::find(std::uint32_t number) const {
    for (const Npc& npc : m_npcs) {
        if (npc.number == number) {
            return &npc;
        }
    }
    return nullptr;
}

} // namespace mm6r::data
