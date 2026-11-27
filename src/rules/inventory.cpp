#include "mm6r/rules/inventory.h"

#include "mm6r/data/item_table.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace mm6r::rules {

namespace {

constexpr int kCellPixels = 32;
// A cell, and another for each 32 pixels past 14 (read from the exe).
constexpr int kLeastPixels = 14;

bool equalsIgnoringCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        };
        return lower(x) == lower(y);
    });
}

std::size_t cellAt(int column, int row) {
    return (static_cast<std::size_t>(row) * kBagColumns) + static_cast<std::size_t>(column);
}

} // namespace

ItemShape shapeOfIcon(int width, int height) noexcept {
    const auto cells = [](int pixels) {
        return ((std::max(pixels, kLeastPixels) - kLeastPixels) / kCellPixels) + 1;
    };
    return {.columns = cells(width), .rows = cells(height)};
}

bool fits(const Character& character, ItemShape shape, std::size_t cell) {
    const auto column = static_cast<int>(cell % kBagColumns);
    const auto row = static_cast<int>(cell / kBagColumns);
    if (row >= kBagRows || column + shape.columns > kBagColumns || row + shape.rows > kBagRows) {
        return false;
    }
    for (int r = row; r < row + shape.rows; ++r) {
        for (int c = column; c < column + shape.columns; ++c) {
            if (character.inventory[cellAt(c, r)] != 0) {
                return false;
            }
        }
    }
    return true;
}

std::optional<std::size_t> findRoom(const Character& character, ItemShape shape) {
    // Column by column, top to bottom (measured: items bought go there).
    for (int column = 0; column < kBagColumns; ++column) {
        for (int row = 0; row < kBagRows; ++row) {
            const auto cell =
                (static_cast<std::size_t>(row) * kBagColumns) + static_cast<std::size_t>(column);
            if (cell < character.inventory.size() && fits(character, shape, cell)) {
                return cell;
            }
        }
    }
    return std::nullopt;
}

std::optional<int> putInBag(Character& character, const CharacterItem& item, ItemShape shape,
                            std::size_t cell) {
    if (item.number == 0 || !fits(character, shape, cell)) {
        return std::nullopt;
    }
    // A free entry: no number, and named by no cell and no slot.
    std::size_t entry = 0;
    for (; entry < character.items.size(); ++entry) {
        const auto index = static_cast<int>(entry) + 1;
        if (character.items[entry].number == 0 &&
            std::ranges::find(character.inventory, index) == character.inventory.end() &&
            std::ranges::find(character.equipment, index) == character.equipment.end()) {
            break;
        }
    }
    if (entry == character.items.size()) {
        return std::nullopt;
    }
    character.items[entry] = item;
    const auto index = static_cast<int>(entry) + 1;
    const auto column = static_cast<int>(cell % kBagColumns);
    const auto row = static_cast<int>(cell / kBagColumns);
    for (int r = row; r < row + shape.rows; ++r) {
        for (int c = column; c < column + shape.columns; ++c) {
            character.inventory[cellAt(c, r)] = -(static_cast<int>(cell) + 1);
        }
    }
    character.inventory[cell] = index;
    return index;
}

std::optional<CharacterItem> takeFromBag(Character& character, std::size_t cell) {
    if (cell >= character.inventory.size() || character.inventory[cell] == 0) {
        return std::nullopt;
    }
    const auto value = character.inventory[cell];
    const auto start = value > 0 ? cell : static_cast<std::size_t>(-value - 1);
    const auto index = character.inventory[start];
    if (index <= 0 || static_cast<std::size_t>(index) > character.items.size()) {
        return std::nullopt;
    }
    for (auto& covered : character.inventory) {
        if (covered == -(static_cast<int>(start) + 1)) {
            covered = 0;
        }
    }
    character.inventory[start] = 0;
    return std::exchange(character.items[static_cast<std::size_t>(index) - 1], CharacterItem{});
}

std::optional<EquipmentSlot> slotFor(const data::Item& item, const Character& character) {
    constexpr std::array<std::pair<std::string_view, EquipmentSlot>, 13> kSlots = {{
        {"Weapon", EquipmentSlot::MainHand},
        {"Weapon2", EquipmentSlot::MainHand},
        {"Weapon1or2", EquipmentSlot::MainHand},
        {"WeaponW", EquipmentSlot::MainHand},
        {"Missile", EquipmentSlot::Bow},
        {"Armor", EquipmentSlot::Armor},
        {"Shield", EquipmentSlot::OffHand},
        {"Helm", EquipmentSlot::Helm},
        {"Belt", EquipmentSlot::Belt},
        {"Cloak", EquipmentSlot::Cloak},
        {"Gauntlets", EquipmentSlot::Gauntlets},
        {"Boots", EquipmentSlot::Boots},
        {"Amulet", EquipmentSlot::Amulet},
    }};
    if (equalsIgnoringCase(item.equipStat, "Ring")) {
        for (auto slot = static_cast<std::size_t>(EquipmentSlot::Ring1); slot < kEquipmentSlots; ++slot) {
            if (character.equipment[slot] == 0) {
                return static_cast<EquipmentSlot>(slot);
            }
        }
        return EquipmentSlot::Ring1;
    }
    for (const auto& [stat, slot] : kSlots) {
        if (equalsIgnoringCase(item.equipStat, stat)) {
            return slot;
        }
    }
    return std::nullopt;
}

} // namespace mm6r::rules
