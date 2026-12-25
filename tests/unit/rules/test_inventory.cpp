#include "mm6r/data/item_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/party_save.h"
#include "mm6r/rules/inventory.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::rules::Character;
using mm6r::rules::EquipmentSlot;
using mm6r::rules::findRoom;
using mm6r::rules::fits;
using mm6r::rules::ItemShape;
using mm6r::rules::putInBag;
using mm6r::rules::shapeOfIcon;
using mm6r::rules::slotFor;
using mm6r::rules::takeFromBag;

namespace {

Character emptyCharacter() {
    Character c;
    c.items.resize(mm6r::data::SavedCharacter::kItems);
    return c;
}

} // namespace

TEST_CASE("shapeOfIcon: a cell more for each 32 pixels past 14 of a side, read from the exe") {
    CHECK(shapeOfIcon(46, 45).columns == 2);
    CHECK(shapeOfIcon(46, 45).rows == 1);
    CHECK(shapeOfIcon(45, 184).columns == 1);
    CHECK(shapeOfIcon(45, 184).rows == 6);
    CHECK(shapeOfIcon(70, 145).columns == 2);
    CHECK(shapeOfIcon(70, 145).rows == 5);
    CHECK(shapeOfIcon(38, 109).rows == 3);
    CHECK(shapeOfIcon(10, 8).columns == 1);
    CHECK(shapeOfIcon(10, 8).rows == 1);
}

TEST_CASE("the bag takes items where they fit and gives them back") {
    auto c = emptyCharacter();
    const ItemShape sword{.columns = 1, .rows = 6};
    const ItemShape shield{.columns = 2, .rows = 2};
    CHECK(findRoom(c, sword) == 0U);
    const auto first = putInBag(c, {.number = 1}, sword, 0);
    REQUIRE(first.has_value());
    CHECK(*first == 1);
    CHECK(c.inventory[0] == 1);
    CHECK(c.inventory[70] == -1);
    CHECK_FALSE(fits(c, shield, 0));
    // Column by column, as the original fills a bag (an item bought goes
    // under the others of the first column it fits in): below the sword.
    CHECK(findRoom(c, shield) == 14U * 6);
    CHECK(findRoom(c, ItemShape{.columns = 1, .rows = 4}) == 1U);
    // The last column and row bound a shape.
    CHECK_FALSE(fits(c, shield, 13));
    CHECK_FALSE(fits(c, shield, (14 * 8) + 2));
    CHECK(fits(c, shield, (14 * 7) + 12));
    const auto second = putInBag(c, {.number = 84}, shield, 2);
    REQUIRE(second.has_value());
    CHECK(*second == 2);
    CHECK_FALSE(putInBag(c, {.number = 5}, shield, 3).has_value());
    // Taking from a covered cell takes the whole item.
    const auto taken = takeFromBag(c, (14 * 1) + 3);
    REQUIRE(taken.has_value());
    CHECK(taken.value_or(mm6r::rules::CharacterItem{}).number == 84);
    CHECK(c.inventory[2] == 0);
    CHECK(c.inventory[14 + 3] == 0);
    CHECK(c.items[1].number == 0);
    CHECK_FALSE(takeFromBag(c, 2).has_value());
    CHECK(c.inventory[0] == 1);
}

TEST_CASE("swapInBag lays the item held where the one clicked lay, else where it fits, read from the exe") {
    const ItemShape small{.columns = 1, .rows = 1};
    const ItemShape tall{.columns = 1, .rows = 3};
    const auto shapeOf = [&](const mm6r::rules::CharacterItem& item) {
        return item.number == 7 ? tall : small;
    };
    auto c = emptyCharacter();
    REQUIRE(putInBag(c, {.number = 7}, tall, 1).has_value());
    REQUIRE(putInBag(c, {.number = 8}, small, (14 * 8) + 2).has_value()); // the lowest row
    // A click on its lowest cell: the held one goes to its top, it to the hand.
    const auto first = mm6r::rules::swapInBag(c, {.number = 9}, small, 14 * 2 + 1, shapeOf);
    REQUIRE(first.has_value());
    CHECK(first.value_or(mm6r::rules::CharacterItem{}).number == 7);
    REQUIRE(c.inventory[1] > 0);
    CHECK(c.items[static_cast<std::size_t>(c.inventory[1]) - 1].number == 9);
    CHECK(c.inventory[14 + 1] == 0);
    // Too tall for the place of the small one: laid where it fits.
    const auto second = mm6r::rules::swapInBag(c, {.number = 7}, tall, (14 * 8) + 2, shapeOf);
    REQUIRE(second.has_value());
    CHECK(second.value_or(mm6r::rules::CharacterItem{}).number == 8);
    CHECK(c.inventory[(14 * 8) + 2] == 0);
    REQUIRE(c.inventory[0] > 0);
    CHECK(c.items[static_cast<std::size_t>(c.inventory[0]) - 1].number == 7);
    // No room anywhere: all as it was.
    auto full = emptyCharacter();
    for (std::size_t cell = 0; cell < full.inventory.size(); ++cell) {
        REQUIRE(putInBag(full, {.number = 8}, small, cell).has_value());
    }
    CHECK_FALSE(mm6r::rules::swapInBag(full, {.number = 7}, tall, 0, shapeOf).has_value());
    CHECK(full.items[static_cast<std::size_t>(full.inventory[0]) - 1].number == 8);
    // An empty cell: nothing to swap.
    auto empty = emptyCharacter();
    CHECK_FALSE(mm6r::rules::swapInBag(empty, {.number = 7}, tall, 0, shapeOf).has_value());
}

TEST_CASE("giveBag moves a bag into another's, as much as fits") {
    const auto one = [](const mm6r::rules::CharacterItem&) { return ItemShape{}; };
    auto from = emptyCharacter();
    auto to = emptyCharacter();
    REQUIRE(putInBag(from, {.number = 7}, ItemShape{}, 0).has_value());
    REQUIRE(putInBag(from, {.number = 8}, ItemShape{}, 15).has_value());
    CHECK(mm6r::rules::giveBag(from, to, one) == 0);
    CHECK(from.inventory[0] == 0);
    CHECK(from.inventory[15] == 0);
    CHECK(to.inventory[0] > 0);
    CHECK(to.inventory[14] > 0); // the next free place, column by column
    // A full bag takes nothing: it stays.
    auto full = emptyCharacter();
    full.inventory.fill(-1);
    REQUIRE(putInBag(from, {.number = 9}, ItemShape{}, 0).has_value());
    CHECK(mm6r::rules::giveBag(from, full, one) == 1);
    CHECK(from.inventory[0] > 0);
}

TEST_CASE("slotFor follows the equip stat; rings take the first free ring") {
    mm6r::data::Item item;
    auto c = emptyCharacter();
    item.equipStat = "Weapon1or2";
    CHECK(slotFor(item, c) == EquipmentSlot::MainHand);
    item.equipStat = "Shield";
    CHECK(slotFor(item, c) == EquipmentSlot::OffHand);
    item.equipStat = "Missile";
    CHECK(slotFor(item, c) == EquipmentSlot::Bow);
    item.equipStat = "cloak";
    CHECK(slotFor(item, c) == EquipmentSlot::Cloak);
    item.equipStat = "Ring";
    CHECK(slotFor(item, c) == EquipmentSlot::Ring1);
    c.equipment[static_cast<std::size_t>(EquipmentSlot::Ring1)] = 1;
    CHECK(slotFor(item, c) == EquipmentSlot::Ring2);
    item.equipStat = "Bottle";
    CHECK_FALSE(slotFor(item, c).has_value());
}

TEST_CASE("putOn: the two hands share a weapon of both, as the exe") {
    using mm6r::rules::CharacterItem;
    using mm6r::rules::PutOn;
    const auto items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t1\tWeapon\tSword\t3d3\t2\r\n"
                                    "2\tb\tPole\t1\tWeapon2\tStaff\t2d4\t0\r\n"
                                    "3\tc\tBoard\t1\tShield\tShield\t4\t0\r\n",
                                    "ITEMS.TXT")
            .value());
    const auto wears = [&items](Character& c, std::optional<CharacterItem>& held, EquipmentSlot slot) {
        return mm6r::rules::putOn(c, held, slot, *items.find(held.value_or(CharacterItem{}).number), items);
    };
    const auto number = [](const Character& c, EquipmentSlot slot) {
        const auto* worn = c.equipped(slot);
        return worn != nullptr ? worn->number : 0;
    };
    auto c = emptyCharacter();
    std::optional<CharacterItem> held = CharacterItem{.number = 1};
    CHECK(wears(c, held, EquipmentSlot::MainHand) == PutOn::Worn);
    CHECK_FALSE(held);
    held = CharacterItem{.number = 1};
    CHECK(wears(c, held, EquipmentSlot::OffHand) == PutOn::Worn);
    CHECK_FALSE(held);

    // Both hold something: neither is put away for a weapon of both.
    held = CharacterItem{.number = 2};
    CHECK(wears(c, held, EquipmentSlot::MainHand) == PutOn::HandsFull);
    CHECK(held.value_or(CharacterItem{}).number == 2);
    CHECK(number(c, EquipmentSlot::MainHand) == 1);
    CHECK(number(c, EquipmentSlot::OffHand) == 1);

    // One thing, in either hand: it comes out.
    c = emptyCharacter();
    held = CharacterItem{.number = 3};
    CHECK(wears(c, held, EquipmentSlot::OffHand) == PutOn::Worn);
    held = CharacterItem{.number = 2};
    CHECK(wears(c, held, EquipmentSlot::MainHand) == PutOn::Worn);
    CHECK(held.value_or(CharacterItem{}).number == 3);
    CHECK(number(c, EquipmentSlot::MainHand) == 2);
    CHECK(number(c, EquipmentSlot::OffHand) == 0);
    CHECK(mm6r::rules::handsTaken(c, items));

    // And a shield puts the weapon of both out.
    CHECK(wears(c, held, EquipmentSlot::OffHand) == PutOn::Worn);
    CHECK(held.value_or(CharacterItem{}).number == 2);
    CHECK(number(c, EquipmentSlot::MainHand) == 0);
    CHECK(number(c, EquipmentSlot::OffHand) == 3);
    CHECK_FALSE(mm6r::rules::handsTaken(c, items));

    // No place among the items: it stays in the hand.
    for (auto& item : c.items) {
        item.number = 3;
    }
    held = CharacterItem{.number = 1};
    CHECK(wears(c, held, EquipmentSlot::MainHand) == PutOn::NoRoom);
    CHECK(held);
}

TEST_CASE("saves: every item in the bags of the original's saves has the shape of its icon" *
          doctest::skip(!mm6r::test::hasSaves() || !mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto text = mm6r::data::unpackDataFile(icons.value().data("items.txt").value(), "items.txt");
    REQUIRE(text.ok());
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(text.value().data()), text.value().size()),
        "items.txt");
    const auto items = mm6r::data::ItemTable::parse(table.value());
    int checked = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto save = mm6r::data::LodArchive::open(file.path());
        REQUIRE(save.ok());
        const auto party = mm6r::data::parsePartySave(save.value().data("party.bin").value(), "party.bin");
        REQUIRE(party.ok());
        for (const auto& character : party.value().characters) {
            for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
                const auto index = character.inventory[cell];
                if (index <= 0) {
                    continue;
                }
                const auto* kind = items.find(character.items[static_cast<std::size_t>(index) - 1].number);
                REQUIRE(kind != nullptr);
                const auto image =
                    mm6r::data::decodeLodImage(icons.value().data(kind->picture).value(), kind->picture);
                REQUIRE(image.ok());
                const auto shape = shapeOfIcon(image.value().width, image.value().height);
                int columns = 0;
                int rows = 0;
                for (std::size_t k = 0; k < character.inventory.size(); ++k) {
                    const bool covered = k == cell || character.inventory[k] == -(static_cast<int>(cell) + 1);
                    if (covered && k / 14 == cell / 14) {
                        ++columns;
                    }
                    if (covered && k % 14 == cell % 14) {
                        ++rows;
                    }
                }
                CAPTURE(kind->picture);
                CHECK(shape.columns == columns);
                CHECK(shape.rows == rows);
                ++checked;
            }
        }
    }
    MESSAGE(checked, " items checked");
}

TEST_CASE("packBag lays the bag's items anew to its left, the largest first") {
    auto c = emptyCharacter();
    const auto shapeOf = [](const mm6r::rules::CharacterItem& item) {
        return item.number == 1 ? ItemShape{.columns = 1, .rows = 6} : ItemShape{.columns = 2, .rows = 2};
    };
    // A shield at the far right, a sword in the middle.
    REQUIRE(putInBag(c, {.number = 2}, shapeOf({.number = 2}), 12));
    REQUIRE(putInBag(c, {.number = 1}, shapeOf({.number = 1}), 7));
    CHECK(mm6r::rules::packBag(c, shapeOf));
    // The sword (6 high) first at the top left, the shield under it in the
    // same columns (row 6, column 0).
    CHECK(c.items.at(static_cast<std::size_t>(c.inventory[0]) - 1).number == 1);
    CHECK(c.items.at(static_cast<std::size_t>(c.inventory[84]) - 1).number == 2);
    CHECK(c.inventory[12] == 0);
    CHECK_FALSE(mm6r::rules::packBag(c, shapeOf)); // packed already
}
