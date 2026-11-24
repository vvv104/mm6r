#include "mm6r/data/item_table.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/shop.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>

namespace {

mm6r::rules::ShopRules mm6Shops() {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    auto rules = mm6r::rules::parseShopRules(text.str(), "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

mm6r::data::ItemTable testItems() {
    return mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t50\tWeapon\tSword\t3d3\t0\r\n"
                                    "2\tb\tKnife\t15\tWeapon\tDagger\t2d2\t0\r\n"
                                    "3\tc\tPike\t30\tWeapon1or2\tSpear\t2d6\t0\r\n"
                                    "4\td\tMail\t400\tArmor\tChain\t8\t0\r\n"
                                    "5\te\tBook\t200\tBook\tMisc\tS1\t0\r\n",
                                    "ITEMS.TXT")
            .value());
}

} // namespace

TEST_CASE("shops: the kinds of shops and what they buy") {
    const auto rules = mm6Shops();
    const auto items = testItems();
    const auto* weapons = rules.kindOf("Weapon Shop");
    REQUIRE(weapons != nullptr);
    CHECK(weapons->goods == 6); // measured: six on the table of the Knife Shoppe
    CHECK(weapons->shelf == "WEPNTABL");
    CHECK(shopBuys(*weapons, *items.find(1)));
    CHECK_FALSE(shopBuys(*weapons, *items.find(5))); // measured: "not interested in such things"
    const auto* general = rules.kindOf("General Store");
    REQUIRE(general != nullptr);
    CHECK(general->general);
    CHECK(shopBuys(*general, *items.find(5)));
    CHECK(rules.kindOf("Stables") == nullptr);
}

TEST_CASE("shops: a note gives the level and the kinds of the goods") {
    const auto rules = mm6Shops();
    const auto items = testItems();
    const auto goods = goodsOf(rules, "L2 Sword,Dagger");
    REQUIRE(goods.has_value());
    CHECK(goods->level == 2);
    CHECK(goods->accepts(*items.find(1)));
    CHECK(goods->accepts(*items.find(2)));
    CHECK_FALSE(goods->accepts(*items.find(3)));
    const auto all = goodsOf(rules, "L1 Weap");
    REQUIRE(all.has_value());
    CHECK(all->accepts(*items.find(3)));
    CHECK_FALSE(all->accepts(*items.find(4)));
    CHECK(goodsOf(rules, "L3 Leat,Chai,Shld,Plate, H or G")->accepts(*items.find(4)));
    CHECK_FALSE(goodsOf(rules, "Weapon Shop gets:").has_value());
}
