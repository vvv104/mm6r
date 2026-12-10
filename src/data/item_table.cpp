#include "mm6r/data/item_table.h"

#include <algorithm>
#include <string_view>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kPictureColumn = 1;
constexpr std::size_t kNameColumn = 2;
constexpr std::size_t kValueColumn = 3;
constexpr std::size_t kEquipStatColumn = 4;
constexpr std::size_t kSkillGroupColumn = 5;
constexpr std::size_t kMod1Column = 6;
constexpr std::size_t kMod2Column = 7;
constexpr std::size_t kMaterialColumn = 8;
constexpr std::size_t kDifficultyColumn = 9;
constexpr std::size_t kUnidentifiedColumn = 10;
constexpr std::size_t kSpriteColumn = 11;
constexpr std::size_t kEquipXColumn = 13;
constexpr std::size_t kEquipYColumn = 14;
constexpr std::size_t kNotesColumn = 15;

std::uint32_t unsignedCell(const TabTable& table, std::size_t row, std::size_t column) {
    const auto value = cellNumber(table.cell(row, column));
    return value && *value > 0 ? static_cast<std::uint32_t>(*value) : 0;
}

// A cell with the quotes about it left out.
std::string unquoted(std::string_view cell) {
    if (cell.size() >= 2 && cell.front() == '"' && cell.back() == '"') {
        cell = cell.substr(1, cell.size() - 2);
    }
    return std::string(cell);
}

} // namespace

ItemTable ItemTable::parse(const TabTable& table) {
    ItemTable items;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto number = cellNumber(table.cell(r, kNumberColumn));
        if (!number || *number <= 0) {
            continue;
        }
        items.m_items.push_back({.number = static_cast<std::uint32_t>(*number),
                                 .picture = std::string(table.cell(r, kPictureColumn)),
                                 .name = std::string(table.cell(r, kNameColumn)),
                                 .value = unsignedCell(table, r, kValueColumn),
                                 .equipStat = std::string(table.cell(r, kEquipStatColumn)),
                                 .skillGroup = std::string(table.cell(r, kSkillGroupColumn)),
                                 .mod1 = std::string(table.cell(r, kMod1Column)),
                                 .mod2 = cellNumber(table.cell(r, kMod2Column)).value_or(0),
                                 .material = std::string(table.cell(r, kMaterialColumn)),
                                 .difficulty = static_cast<int>(unsignedCell(table, r, kDifficultyColumn)),
                                 .unidentifiedName = std::string(table.cell(r, kUnidentifiedColumn)),
                                 .sprite = static_cast<std::uint16_t>(unsignedCell(table, r, kSpriteColumn)),
                                 .equipX = cellNumber(table.cell(r, kEquipXColumn)).value_or(0),
                                 .equipY = cellNumber(table.cell(r, kEquipYColumn)).value_or(0),
                                 .notes = unquoted(table.cell(r, kNotesColumn))});
    }
    return items;
}

const Item* ItemTable::find(std::int32_t number) const {
    if (number <= 0) {
        return nullptr;
    }
    const auto wanted = static_cast<std::uint32_t>(number);
    const auto it =
        std::ranges::find_if(m_items, [wanted](const Item& item) { return item.number == wanted; });
    return it == m_items.end() ? nullptr : &*it;
}

} // namespace mm6r::data
