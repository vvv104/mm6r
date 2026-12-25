#pragma once

#include "mm6r/rules/character.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

namespace mm6r::data {
struct Item;
class ItemTable;
} // namespace mm6r::data

namespace mm6r::rules {

// The bag of a character: 14 cells by 9 rows (the layout of a save, 03).
inline constexpr int kBagColumns = 14;
inline constexpr int kBagRows = 9;

// The cells an item covers in the bag.
struct ItemShape {
    int columns = 1;
    int rows = 1;
};

// The shape of an item whose icon is `width` × `height` pixels: a cell, and
// another for each 32 pixels a side has past 14 (read from the exe; it fits
// every item in the bags of the original's saves, 08).
[[nodiscard]] ItemShape shapeOfIcon(int width, int height) noexcept;

// The cell where an item of `shape` can lie with its top left corner, the
// first free one column by column, top to bottom (as the original); nullopt if the bag has no room.
[[nodiscard]] std::optional<std::size_t> findRoom(const Character& character, ItemShape shape);

// The first cell row by row, left to right, where an item of `shape` fits
// (as the exe lays a new party's items); nullopt if the bag has no room.
[[nodiscard]] std::optional<std::size_t> findRoomByRows(const Character& character, ItemShape shape);

// Whether an item of `shape` fits with its top left corner at `cell`.
[[nodiscard]] bool fits(const Character& character, ItemShape shape, std::size_t cell);

// Puts `item` into the bag at `cell` (which `fits`), into the first free
// entry of `items`; the index + 1 it got, or nullopt if it does not fit or
// no entry is free.
std::optional<int> putInBag(Character& character, const CharacterItem& item, ItemShape shape,
                            std::size_t cell);

// Lays the bag's items anew to its left (the user's design): the largest
// first, each at the first free place column by column (`findRoom`); if one
// would not fit so, as they lay, left to right; if neither, as it was.
// Whether it changed.
bool packBag(Character& character, const std::function<ItemShape(const CharacterItem&)>& shapeOf);

// Moves the items of `from`'s bag into `to`'s, column by column, each to
// the first free place there (`findRoom`); what does not fit stays. How many
// stayed.
std::size_t giveBag(Character& from, Character& to,
                    const std::function<ItemShape(const CharacterItem&)>& shapeOf);

// Takes the item that covers `cell` out of the bag; it, or nullopt if the
// cell is empty.
std::optional<CharacterItem> takeFromBag(Character& character, std::size_t cell);

// `held` laid in the place of the item that covers `cell` (read from the
// exe, 0x4204d8): that one is taken out, `held` goes where its top left
// corner was, else to the first free place (findRoom); if neither, all
// stays as it was. The item taken, to the hand; nullopt if the cell is
// empty or `held` has no room.
std::optional<CharacterItem> swapInBag(Character& character, const CharacterItem& held, ItemShape heldShape,
                                       std::size_t cell,
                                       const std::function<ItemShape(const CharacterItem&)>& shapeOf);

// Where an item of the kind `item` (ITEMS.TXT) is worn: its equip stat;
// nullopt for what is not worn (scrolls, potions...). Rings go to the first
// free ring slot of `character`, or Ring1.
[[nodiscard]] std::optional<EquipmentSlot> slotFor(const data::Item& item, const Character& character);

enum class PutOn : std::uint8_t { Worn, HandsFull, NoRoom };

// Puts `held`, of the kind `item`, on in `slot`; what it takes the place of
// comes to `held`. A weapon of both hands takes the place of what either
// holds, not of two things at once (HandsFull), and what the left hand takes
// puts such a weapon out of them (read from the exe, FUN_00459ff0). Nothing
// changes unless Worn.
PutOn putOn(Character& character, std::optional<CharacterItem>& held, EquipmentSlot slot,
            const data::Item& item, const data::ItemTable& items);

// Whether the weapon in `character`'s right hand takes both.
[[nodiscard]] bool handsTaken(const Character& character, const data::ItemTable& items);

} // namespace mm6r::rules
