#include "mm6r/data/npc_table.h"

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kNameColumn = 1;
constexpr std::size_t kPictureColumn = 2;
constexpr std::size_t kFameColumn = 4;
constexpr std::size_t kReputationColumn = 5;
constexpr std::size_t kHouseColumn = 6;
constexpr std::size_t kProfessionColumn = 7;
constexpr std::size_t kJoinColumn = 8;
constexpr std::size_t kNewsColumn = 9;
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
        npc.fame = cellNumber(table.cell(r, kFameColumn)).value_or(0);
        npc.reputation = cellNumber(table.cell(r, kReputationColumn)).value_or(0);
        npc.house = unsignedCell(table, r, kHouseColumn);
        if (const auto cell = cellNumber(table.cell(r, kHouseColumn)); cell && *cell < 0) {
            npc.house = Npc::kNoHouse;
        }
        npc.profession = unsignedCell(table, r, kProfessionColumn);
        npc.joins = unsignedCell(table, r, kJoinColumn) != 0;
        npc.news = unsignedCell(table, r, kNewsColumn) != 0;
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

ProfessionTable ProfessionTable::parse(const TabTable& table) {
    constexpr std::size_t kName = 1;
    constexpr std::size_t kChance = 2;
    constexpr std::size_t kCost = 3;
    constexpr std::size_t kPersonality = 4;
    constexpr std::size_t kBenefit = 6;
    constexpr std::size_t kJoinText = 7;
    ProfessionTable out;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto number = cellNumber(table.cell(r, kNumberColumn));
        if (!number || *number <= 0) {
            continue;
        }
        NpcProfession profession;
        profession.number = static_cast<std::uint32_t>(*number);
        profession.name = std::string(table.cell(r, kName));
        profession.chance = static_cast<int>(unsignedCell(table, r, kChance));
        profession.joinCost = static_cast<int>(unsignedCell(table, r, kCost));
        profession.personality = std::string(table.cell(r, kPersonality));
        profession.benefit = std::string(table.cell(r, kBenefit));
        profession.joinText = std::string(table.cell(r, kJoinText));
        out.m_professions.push_back(std::move(profession));
    }
    return out;
}

void ProfessionTable::addTalk(const TabTable& table) {
    constexpr std::size_t kFirstTopic = 2;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto number = unsignedCell(table, r, kNumberColumn);
        for (auto& profession : m_professions) {
            if (number == 0 || profession.number != number) {
                continue;
            }
            for (std::size_t day = 0; day < profession.talk.size(); ++day) {
                profession.talk.at(day) = {std::string(table.cell(r, kFirstTopic + (2 * day))),
                                           std::string(table.cell(r, kFirstTopic + (2 * day) + 1))};
            }
        }
    }
}

const NpcProfession* ProfessionTable::find(std::uint32_t number) const {
    for (const auto& profession : m_professions) {
        if (profession.number == number) {
            return &profession;
        }
    }
    return nullptr;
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
