#include "mm6r/data/house_table.h"
#include "mm6r/data/numbered_text.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>

using mm6r::data::House;
using mm6r::data::HouseTable;
using mm6r::data::NumberedText;
using mm6r::data::TabTable;

namespace {

// A row of 2DEvents.txt: number, number, type, map, picture, name, owner,
// title, 5 unused, A, B, C, notes, empty, open, closed.
std::string row(const std::string& number, const std::string& type, const std::string& name,
                const std::string& open, const std::string& closed, const std::string& a = "") {
    return number + "\t" + number + "\t" + type + "\tE3\t2\t" + name +
           "\tCaine\tBlacksmith\t0\t0\t0\t0\t1.5\t" + a + "\t-\t-\t\t\t" + open + "\t" + closed +
           "\t0\t0\t0\t\r\n";
}

} // namespace

TEST_CASE("HouseTable reads the houses of 2DEvents.txt") {
    const auto table =
        TabTable::parse("2D Events\t\r\n#\t#\tType\r\n" + row("1", "Weapon Shop", "The Knife", "6", "18") +
                            row("48", "Stables", "Coach Company", "5", "18", "\"Castle D3,M,W,F,2\"") +
                            row("172", "House R1", "Home", "", ""),
                        "2DEvents.txt");
    REQUIRE(table.ok());
    const auto houses = HouseTable::parse(table.value());
    REQUIRE(houses.houses().size() == 3);
    const House* shop = houses.find(1);
    REQUIRE(shop != nullptr);
    CHECK(shop->type == "Weapon Shop");
    CHECK(shop->name == "The Knife");
    CHECK(shop->owner == "Caine");
    CHECK(shop->title == "Blacksmith");
    CHECK(shop->map == "E3");
    CHECK(shop->picture == 2);
    CHECK(shop->opens == 6);
    CHECK(shop->closes == 18);
    CHECK(shop->multiplier == doctest::Approx(1.5));
    CHECK(houses.find(48)->notes[0] == "Castle D3,M,W,F,2");
    CHECK_FALSE(houses.find(172)->opens.has_value());
    CHECK(houses.find(2) == nullptr);
}

TEST_CASE("HouseTable reads the way on of a house to a map") {
    const std::string middle(18, '\t');
    const auto table =
        TabTable::parse("165\t1" + middle + "\t5\t49\t167\tEnter\r\n" + // the council's
                            "286\t4" + middle + "\t7\t47\t-2\r\n" + "153\t1" + middle +
                            "\tThrone\t2D 154\t\tEnter\r\n" + "48\t1" + middle + "\t0\t0\t0\r\n",
                        "2DEvents.txt");
    REQUIRE(table.ok());
    const auto houses = HouseTable::parse(table.value());
    CHECK(houses.find(165)->exitPicture == 5);
    CHECK(houses.find(165)->exitMap == 49);
    CHECK(houses.find(165)->exitQuest == 167);
    CHECK(houses.find(286)->exitMap == 47);
    CHECK(houses.find(286)->exitQuest == -2);
    CHECK(houses.find(153)->exitMap == 0);
    CHECK(houses.find(153)->icon == "Throne");
    CHECK(houses.find(48)->exitMap == 0);
}

TEST_CASE("House::openAt keeps the hours, past midnight too") {
    House shop;
    shop.opens = 6;
    shop.closes = 18;
    CHECK_FALSE(shop.openAt(5.9f));
    CHECK(shop.openAt(6.0f));
    CHECK(shop.openAt(17.9f));
    CHECK_FALSE(shop.openAt(18.0f));

    House tavern;
    tavern.opens = 5;
    tavern.closes = 2;
    CHECK(tavern.openAt(23.0f));
    CHECK(tavern.openAt(1.5f));
    CHECK_FALSE(tavern.openAt(3.0f));
    CHECK(tavern.openAt(5.0f));

    CHECK(House{}.openAt(3.0f)); // a home has no hours
}

TEST_CASE("NumberedText finds the game's strings by number") {
    const auto table = TabTable::parse("0\tAC\r\n2\tAdd to Stat\r\n\t\r\n", "GLOBAL.TXT");
    REQUIRE(table.ok());
    const auto text = NumberedText::parse(table.value());
    CHECK(text.at(0) == "AC");
    CHECK(text.at(2) == "Add to Stat");
    CHECK(text.at(1).empty());
    CHECK(text.at(99).empty());
}
