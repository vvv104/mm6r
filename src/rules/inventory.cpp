#include "mm6r/rules/inventory.h"

#include "mm6r/data/item_table.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

namespace {

constexpr int kCellPixels = 32;
// A cell, and another for each 32 pixels past 14 (read from the exe).
constexpr int kLeastPixels = 14;

constexpr std::string_view kTwoHanded = "Weapon2";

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

std::optional<std::size_t> findRoomByRows(const Character& character, ItemShape shape) {
    for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
        if (fits(character, shape, cell)) {
            return cell;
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

bool packBag(Character& character, const std::function<ItemShape(const CharacterItem&)>& shapeOf) {
    struct Laid {
        int index = 0;
        ItemShape shape;
        std::size_t cell = 0;
    };
    std::vector<Laid> laid;
    for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
        const int index = character.inventory[cell];
        if (index > 0 && static_cast<std::size_t>(index) <= character.items.size()) {
            laid.push_back({.index = index,
                            .shape = shapeOf(character.items[static_cast<std::size_t>(index) - 1]),
                            .cell = cell});
        }
    }
    const auto before = character.inventory;
    const auto layIn = [&](const std::vector<Laid>& order) {
        character.inventory.fill(0);
        for (const auto& item : order) {
            const auto cell = findRoom(character, item.shape);
            if (!cell) {
                return false;
            }
            const auto column = static_cast<int>(*cell % kBagColumns);
            const auto row = static_cast<int>(*cell / kBagColumns);
            for (int r = row; r < row + item.shape.rows; ++r) {
                for (int c = column; c < column + item.shape.columns; ++c) {
                    character.inventory[cellAt(c, r)] = -(static_cast<int>(*cell) + 1);
                }
            }
            character.inventory[*cell] = item.index;
        }
        return true;
    };
    // As they lay, column by column.
    std::ranges::stable_sort(laid, [](const Laid& a, const Laid& b) {
        return std::pair{a.cell % kBagColumns, a.cell / kBagColumns} <
               std::pair{b.cell % kBagColumns, b.cell / kBagColumns};
    });
    auto largest = laid;
    std::ranges::stable_sort(largest, [](const Laid& a, const Laid& b) {
        return std::pair{a.shape.rows, a.shape.columns} > std::pair{b.shape.rows, b.shape.columns};
    });
    if (!layIn(largest) && !layIn(laid)) {
        character.inventory = before;
    }
    return character.inventory != before;
}

std::size_t giveBag(Character& from, Character& to,
                    const std::function<ItemShape(const CharacterItem&)>& shapeOf) {
    std::size_t stayed = 0;
    for (int column = 0; column < kBagColumns; ++column) {
        for (int row = 0; row < kBagRows; ++row) {
            const auto cell = cellAt(column, row);
            const int index = from.inventory[cell];
            if (index <= 0 || static_cast<std::size_t>(index) > from.items.size()) {
                continue;
            }
            const auto item = from.items[static_cast<std::size_t>(index) - 1];
            const auto shape = shapeOf(item);
            const auto room = findRoom(to, shape);
            if (!room || !putInBag(to, item, shape, *room)) {
                ++stayed;
                continue;
            }
            (void)takeFromBag(from, cell);
        }
    }
    return stayed;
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

std::optional<CharacterItem> swapInBag(Character& character, const CharacterItem& held, ItemShape heldShape,
                                       std::size_t cell,
                                       const std::function<ItemShape(const CharacterItem&)>& shapeOf) {
    if (cell >= character.inventory.size() || character.inventory[cell] == 0) {
        return std::nullopt;
    }
    const auto value = character.inventory[cell];
    const auto start = value > 0 ? cell : static_cast<std::size_t>(-value - 1);
    auto taken = takeFromBag(character, start);
    if (!taken) {
        return std::nullopt;
    }
    if (putInBag(character, held, heldShape, start)) {
        return taken;
    }
    if (const auto room = findRoom(character, heldShape);
        room && putInBag(character, held, heldShape, *room)) {
        return taken;
    }
    (void)putInBag(character, *taken, shapeOf(*taken), start);
    return std::nullopt;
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

bool handsTaken(const Character& character, const data::ItemTable& items) {
    const auto* worn = character.equipped(EquipmentSlot::MainHand);
    const auto* kind = worn != nullptr ? items.find(worn->number) : nullptr;
    return kind != nullptr && equalsIgnoringCase(kind->equipStat, kTwoHanded);
}

PutOn putOn(Character& character, std::optional<CharacterItem>& held, EquipmentSlot slot,
            const data::Item& item, const data::ItemTable& items) {
    if (!held) {
        return PutOn::NoRoom;
    }
    const auto indexAt = [&character](EquipmentSlot s) -> int& {
        return character.equipment.at(static_cast<std::size_t>(s));
    };
    auto from = slot; // whose item comes to the hand
    if (slot == EquipmentSlot::MainHand && equalsIgnoringCase(item.equipStat, kTwoHanded) &&
        indexAt(EquipmentSlot::OffHand) > 0) {
        if (indexAt(EquipmentSlot::MainHand) > 0) {
            return PutOn::HandsFull;
        }
        from = EquipmentSlot::OffHand;
    } else if (slot == EquipmentSlot::OffHand && indexAt(slot) <= 0 && handsTaken(character, items)) {
        from = EquipmentSlot::MainHand;
    }
    if (const int index = std::exchange(indexAt(from), 0); index > 0) {
        indexAt(slot) = index;
        held = std::exchange(character.items.at(static_cast<std::size_t>(index) - 1), *held);
        return PutOn::Worn;
    }
    const auto room = std::ranges::find(character.items, 0, &CharacterItem::number);
    if (room == character.items.end()) {
        return PutOn::NoRoom;
    }
    *room = *held;
    indexAt(slot) = static_cast<int>(room - character.items.begin()) + 1;
    held.reset();
    return PutOn::Worn;
}

} // namespace mm6r::rules
