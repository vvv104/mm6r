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
    // Measured: an armor shop hangs four armors or shields on its stands, four
    // helms or gauntlets stand on its board.
    const auto* armor = rules.kindOf("Armor Shop");
    REQUIRE(armor != nullptr);
    REQUIRE(armor->rows.size() == 2);
    CHECK(armor->rows[0].hang);
    CHECK(armor->rows[0].y == 118);
    CHECK(armor->rows[0].x.size() == 4);
    CHECK_FALSE(armor->rows[1].hang);
    CHECK(armor->rows[1].equip == std::vector<std::string>{"Helm", "Gauntlets"});
    CHECK(weapons->rows.empty());
    // Measured: weapon and armor shops identify and have Special goods, a general store not.
    CHECK(weapons->identifies);
    CHECK(weapons->repairs);
    CHECK_FALSE(general->repairs);
    CHECK(weapons->special);
    CHECK_FALSE(general->identifies);
    CHECK_FALSE(general->special);
    CHECK(identifyPrice(rules, 1.5) == 75); // measured at The Common Defense
}

TEST_CASE("shops: rows of a shelf take the goods they hold, in their order") {
    const auto rules = mm6Shops();
    const auto items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tVest\t50\tArmor\tLeather\t3\t0\r\n"
                                    "2\tb\tCap\t15\tHelm\tMisc\t1\t0\r\n",
                                    "ITEMS.TXT")
            .value());
    const mm6r::data::StandardBonusTable standard;
    const mm6r::data::SpecialBonusTable special;
    mm6r::data::RandomItemTable random;
    random.items = {{.number = 1, .chance = {10, 0, 0, 0, 0, 0}}, {.number = 2, .chance = {10, 0, 0, 0, 0, 0}}};
    const mm6r::rules::ItemTables tables{.items = &items, .standard = &standard, .special = &special,
                                          .random = &random};
    const mm6r::rules::Random first = [](std::size_t) { return std::size_t{0}; };
    const auto* armor = rules.kindOf("Armor Shop");
    REQUIRE(armor != nullptr);
    const auto stock = shopStock(rules, *armor, "L1 Leat,Helm", tables, first);
    REQUIRE(stock.size() == 8);
    CHECK(stock[0].number == 1); // the stands: armor
    CHECK(stock[3].number == 1);
    CHECK(stock[4].number == 2); // the board: helms
    CHECK(stock[7].number == 2);
    // Nothing of a row's kinds: its places stay empty.
    const auto bare = shopStock(rules, *armor, "L1 Leat", tables, first);
    REQUIRE(bare.size() == 8);
    CHECK(bare[0].number == 1);
    CHECK(bare[4].number == 0);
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

TEST_CASE("shops: a guild sells books of its schools and levels to its members") {
    const auto rules = mm6Shops();
    const auto* element = rules.guilds.kindOf("Element Guild");
    REQUIRE(element != nullptr);
    CHECK(element->award == 64);     // measured: the award that let Roderick in
    CHECK(rules.guilds.goods == 12); // measured: twelve books on the shelves
    const auto items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "300\tb1\tTorch Light\t100\tBook\tMisc\tS1\t0\r\n"
                                    "303\tb4\tFire Bolt\t400\tBook\tMisc\tS4\t0\r\n"
                                    "311\tb12\tWizard Eye\t100\tBook\tMisc\tS12\t0\r\n"
                                    "305\tb6\tFireball\t750\tBook\tMisc\tS6\t0\r\n",
                                    "ITEMS.TXT")
            .value());
    // Rolls: fire, level 1; air, level 1; fire, level 4.
    std::vector<std::size_t> rolls{0, 0, 1, 0, 0, 3};
    std::size_t next = 0;
    const mm6r::rules::Random random = [&](std::size_t count) {
        return rolls[next++ % rolls.size()] % count;
    };
    const auto stock = guildStock(rules.guilds, *element, "Type = F, A, W, E, Spells = 1-4", items, random);
    REQUIRE(stock.size() == 12);
    CHECK(stock[0].number == 300);
    CHECK(stock[1].number == 311);
    CHECK(stock[2].number == 303);
    for (const auto& book : stock) {
        CHECK(book.number != 305); // Fireball is of level 6
    }
    CHECK(guildStock(rules.guilds, *element, "Skill = Learning", items, random).empty());
}
