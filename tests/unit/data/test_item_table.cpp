#include "mm6r/data/item_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::ItemTable;
using mm6r::data::TabTable;

TEST_CASE("ItemTable reads the items by number") {
    const auto table =
        TabTable::parse("Item #\tPic File\tName\tValue\r\n"
                        "0\t\t\t\r\n"
                        "1\tlsword1\tLongsword\t50\tWeapon\tSword\t3d3\t6\t8\t1\tLongsword\t1\r\n"
                        "42\tbow1\tLongbow\t100\tMissile\tBow\t5d2\t0\t3\t2\tBow\t12\t0\t0\t0\t\"A bow.\"\r\n"
                        "43\tbow2\tBow\t100\tMissile\tBow\t5d2\t0\t3\t0\tBow\t12\t0\t0\t0\tPlain notes\r\n",
                        "ITEMS.TXT")
            .value();
    const auto items = ItemTable::parse(table);
    REQUIRE(items.items().size() == 3);
    const auto* bow = items.find(42);
    REQUIRE(bow != nullptr);
    CHECK(bow->picture == "bow1");
    CHECK(bow->name == "Longbow");
    CHECK(bow->value == 100);
    CHECK(bow->unidentifiedName == "Bow");
    CHECK(bow->sprite == 12);
    CHECK(bow->equipStat == "Missile");
    CHECK(bow->skillGroup == "Bow");
    CHECK(bow->mod1 == "5d2");
    CHECK(bow->mod2 == 0);
    CHECK(bow->difficulty == 2);
    CHECK(bow->notes == "A bow."); // its quotes left out
    CHECK(items.find(43)->notes == "Plain notes");
    CHECK(items.find(1)->difficulty == 1);
    CHECK(items.find(1)->notes.empty());
    CHECK(items.find(1)->name == "Longsword");
    CHECK(items.find(1)->mod2 == 6);
    CHECK(items.find(0) == nullptr);
    CHECK(items.find(-1) == nullptr);
    CHECK(items.find(44) == nullptr);
}

TEST_CASE("data: ITEMS.TXT has the 580 items of MM6" * doctest::skip(!mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto bytes = mm6r::data::unpackDataFile(icons.value().data("items.txt").value(), "items.txt");
    REQUIRE(bytes.ok());
    const auto table = TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        "items.txt");
    REQUIRE(table.ok());
    const auto items = ItemTable::parse(table.value());
    CHECK(items.items().size() == 580);
    REQUIRE(items.find(580) != nullptr);
    // Every item has a name and an icon but two blank rows, 299 and 399.
    for (const auto& item : items.items()) {
        const bool blank = item.number == 299 || item.number == 399;
        CHECK_MESSAGE(item.name.empty() == blank, item.number);
        CHECK_MESSAGE(item.picture.empty() == blank, item.number);
    }
}
