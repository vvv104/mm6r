#include "mm6r/data/item_table.h"

#include <algorithm>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kPictureColumn = 1;
constexpr std::size_t kNameColumn = 2;
constexpr std::size_t kValueColumn = 3;
constexpr std::size_t kUnidentifiedColumn = 10;
constexpr std::size_t kSpriteColumn = 11;

std::uint32_t unsignedCell(const TabTable& table, std::size_t row, std::size_t column) {
    const auto value = cellNumber(table.cell(row, column));
    return value && *value > 0 ? static_cast<std::uint32_t>(*value) : 0;
}

} // namespace

ItemTable ItemTable::parse(const TabTable& table) {
    ItemTable items;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto number = cellNumber(table.cell(r, kNumberColumn));
        if (!number || *number <= 0) {
            continue;
        }
        items.m_items.push_back(
            {.number = static_cast<std::uint32_t>(*number),
             .picture = std::string(table.cell(r, kPictureColumn)),
             .name = std::string(table.cell(r, kNameColumn)),
             .value = unsignedCell(table, r, kValueColumn),
             .unidentifiedName = std::string(table.cell(r, kUnidentifiedColumn)),
             .sprite = static_cast<std::uint16_t>(unsignedCell(table, r, kSpriteColumn))});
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
