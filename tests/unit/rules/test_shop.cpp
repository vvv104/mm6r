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
    // Measured: a general store's six goods stand on its lower board.
    REQUIRE(general->rows.size() == 1);
    CHECK_FALSE(general->rows[0].hang);
    CHECK(general->rows[0].y == 312);
    CHECK(general->rows[0].x.size() == 6);
    // Read from the exe: weapon, armor and magic shops offer Buy, Sell,
    // Identify, Repair and Special, a general store Buy and Sell alone.
    CHECK(weapons->identifies);
    CHECK(weapons->repairs);
    CHECK_FALSE(general->repairs);
    CHECK(weapons->special);
    const auto* magic = rules.kindOf("Magic Shop");
    REQUIRE(magic != nullptr);
    CHECK(magic->identifies);
    CHECK(magic->repairs);
    CHECK(magic->special);
    CHECK_FALSE(general->identifies);
    CHECK_FALSE(general->special);
}

TEST_CASE("shops: what each kind buys, as the exe tells") {
    const auto rules = mm6Shops();
    const auto items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t50\tWeapon\tSword\t3d3\t0\r\n"
                                    "2\tb\tPike\t30\tWeapon1or2\tSpear\t2d6\t0\r\n"
                                    "3\tc\tMaul\t30\tWeapon2\tAxe\t2d6\t0\r\n"
                                    "4\td\tBow\t30\tMissile\tBow\t2d6\t0\r\n"
                                    "5\te\tWand\t1000\tWeaponW\tMisc\t0\t0\r\n"
                                    "6\tf\tHelm\t100\tHelm\tMisc\t2\t0\r\n"
                                    "7\tg\tMail\t400\tArmor\tChain\t8\t0\r\n"
                                    "8\th\tRing\t500\tRing\tMisc\t0\t0\r\n"
                                    "430\ti\tPouch\t0\tN / A\tMisc\t0\t0\r\n"
                                    "435\tj\tHorn\t0\tN / A\tMisc\t0\t0\r\n"
                                    "436\tk\tGem\t500\tN / A\tMisc\t0\t0\r\n"
                                    "445\tl\tGem\t500\tN / A\tMisc\t0\t0\r\n"
                                    "446\tm\tEye\t0\tN / A\tMisc\t0\t0\r\n",
                                    "ITEMS.TXT")
            .value());
    const auto* weapons = rules.kindOf("Weapon Shop");
    const auto* armor = rules.kindOf("Armor Shop");
    const auto* magic = rules.kindOf("Magic Shop");
    const auto* general = rules.kindOf("General Store");
    REQUIRE((weapons != nullptr && armor != nullptr && magic != nullptr && general != nullptr));
    const auto buys = [&](const mm6r::rules::ShopKind* kind, std::uint32_t number) {
        return shopBuys(*kind, *items.find(number));
    };
    // Weapon shops: Weapon, Weapon1or2, Weapon2 and Missile; not wands.
    CHECK((buys(weapons, 1) && buys(weapons, 2) && buys(weapons, 3) && buys(weapons, 4)));
    CHECK_FALSE(buys(weapons, 5));
    CHECK_FALSE(buys(weapons, 6));
    // Armor shops: armor to boots.
    CHECK((buys(armor, 6) && buys(armor, 7)));
    CHECK_FALSE(buys(armor, 1));
    CHECK_FALSE(buys(armor, 8));
    // Magic shops: all of skill group Misc, wands and helms too.
    CHECK((buys(magic, 5) && buys(magic, 6) && buys(magic, 8) && buys(magic, 436)));
    CHECK_FALSE(buys(magic, 1));
    CHECK_FALSE(buys(magic, 7));
    // General stores: anything; but none takes 430 to 435 or past 445.
    CHECK((buys(general, 1) && buys(general, 436) && buys(general, 445)));
    for (const auto* kind : {weapons, armor, magic, general}) {
        CHECK_FALSE(buys(kind, 430));
        CHECK_FALSE(buys(kind, 435));
        CHECK_FALSE(buys(kind, 446));
    }
}

TEST_CASE(
    "shops: Sell All takes what is known, whole and no artifact; Identify All and Repair All their own") {
    using mm6r::rules::ShopAll;
    using mm6r::rules::takenByAll;
    const auto rules = mm6Shops();
    const auto items = testItems();
    const auto* weapons = rules.kindOf("Weapon Shop");
    REQUIRE(weapons != nullptr);
    const mm6r::rules::ArtifactRules artifacts{.first = 2, .count = 1};
    const auto& blade = *items.find(1);
    const mm6r::rules::CharacterItem known{.number = 1, .flags = mm6r::rules::kIdentified};
    const mm6r::rules::CharacterItem unknown{.number = 1};
    const mm6r::rules::CharacterItem broken{.number = 1,
                                            .flags = mm6r::rules::kIdentified | mm6r::rules::kBroken};
    CHECK(takenByAll(ShopAll::Sell, *weapons, blade, known, artifacts));
    CHECK_FALSE(takenByAll(ShopAll::Sell, *weapons, blade, unknown, artifacts));
    CHECK_FALSE(takenByAll(ShopAll::Sell, *weapons, blade, broken, artifacts));
    const mm6r::rules::CharacterItem artifact{.number = 2, .flags = mm6r::rules::kIdentified};
    CHECK_FALSE(takenByAll(ShopAll::Sell, *weapons, *items.find(2), artifact, artifacts));
    CHECK(takenByAll(ShopAll::Identify, *weapons, blade, unknown, artifacts));
    CHECK_FALSE(takenByAll(ShopAll::Identify, *weapons, blade, known, artifacts));
    // Broken, it is repaired first (W24).
    const mm6r::rules::CharacterItem brokenUnknown{.number = 1, .flags = mm6r::rules::kBroken};
    CHECK_FALSE(takenByAll(ShopAll::Identify, *weapons, blade, brokenUnknown, artifacts));
    CHECK(takenByAll(ShopAll::Repair, *weapons, blade, brokenUnknown, artifacts));
    CHECK(takenByAll(ShopAll::Repair, *weapons, blade, broken, artifacts));
    CHECK_FALSE(takenByAll(ShopAll::Repair, *weapons, blade, known, artifacts));
    // Not what the shop deals in.
    const mm6r::rules::CharacterItem book{.number = 5, .flags = mm6r::rules::kIdentified};
    CHECK_FALSE(takenByAll(ShopAll::Sell, *weapons, *items.find(5), book, artifacts));
}

TEST_CASE("shops: Identify All and Repair All are done only when the party pays for all") {
    using mm6r::rules::paysForAll;
    using mm6r::rules::ShopAll;
    CHECK(paysForAll(ShopAll::Repair, 199, 214));
    CHECK(paysForAll(ShopAll::Repair, 214, 214));
    CHECK_FALSE(paysForAll(ShopAll::Repair, 421, 214));
    CHECK_FALSE(paysForAll(ShopAll::Identify, 300, 214));
    CHECK(paysForAll(ShopAll::Sell, 421, 0)); // selling pays the party
}

TEST_CASE("shops: the goods of each house, read from the exe") {
    const auto rules = mm6Shops();
    // The Knife Shoppe: one-handed weapons of level 1, daggers of level 2 as Special.
    const auto* knives = rules.goodsOf(1, false);
    REQUIRE(knives != nullptr);
    CHECK(knives->level == 1);
    REQUIRE(knives->kinds.size() == 1);
    CHECK(knives->kinds[0] == std::vector<int>{20, 20, 20, 20});
    CHECK(rules.itemKinds.at(20).equip == std::vector<std::string>{"Weapon", "Weapon1or2"});
    CHECK(rules.goodsOf(1, true)->level == 2);
    CHECK(rules.itemKinds.at(rules.goodsOf(1, true)->kinds[0][0]).skills ==
          std::vector<std::string>{"Dagger"});
    // Fine Blades: swords and daggers, half and half.
    CHECK(rules.goodsOf(3, false)->kinds[0] == std::vector<int>{23, 23, 24, 24});
    // The Common Defense: armor and shields on the stands, helms and gauntlets on the board.
    REQUIRE(rules.goodsOf(15, false)->kinds.size() == 2);
    CHECK(rules.goodsOf(15, false)->kinds[1] == std::vector<int>{35, 35, 38, 38});
    // A general store: a cloak or boots, a potion bottle twice, three herbs.
    CHECK(rules.goodsOf(42, false)->picks == std::vector<std::int32_t>{0, 163, 163, 162, 161, 160});
    CHECK(rules.goodsOf(47, false)->level == 3);
    CHECK(rules.kindOf("General Store")->goods == 6);
    CHECK(rules.goodsOf(48, false) == nullptr);
}

TEST_CASE("shops: a place is a kind of its part picked equally, an item of it by the tables") {
    mm6r::rules::ShopRules rules;
    rules.itemKinds = {{1, {.equip = {"Armor"}, .skills = {}}}, {2, {.equip = {"Helm"}, .skills = {}}}};
    rules.randomKinds = {2};
    const auto items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tVest\t50\tArmor\tLeather\t3\t0\r\n"
                                    "2\tb\tCap\t15\tHelm\tMisc\t1\t0\r\n",
                                    "ITEMS.TXT")
            .value());
    const mm6r::data::StandardBonusTable standard;
    const mm6r::data::SpecialBonusTable special;
    mm6r::data::RandomItemTable random;
    random.items = {{.number = 1, .chance = {10, 0, 0, 0, 0, 0}},
                    {.number = 2, .chance = {10, 0, 0, 0, 0, 0}}};
    const mm6r::rules::ItemTables tables{
        .items = &items, .standard = &standard, .special = &special, .random = &random};
    const mm6r::rules::Random first = [](std::size_t) { return std::size_t{0}; };
    mm6r::rules::ShopKind armor;
    armor.type = "Armor Shop";
    armor.goods = 4;
    // Two parts: the first half of the places of the first, the rest of the second.
    const mm6r::rules::HouseGoods parts{.level = 1, .kinds = {{1, 1, 1, 1}, {2, 2, 2, 2}}, .picks = {}};
    const auto stock = shopStock(rules, armor, parts, tables, first);
    REQUIRE(stock.size() == 4);
    CHECK(stock[0].number == 1);
    CHECK(stock[1].number == 1);
    CHECK(stock[2].number == 2);
    CHECK(stock[3].number == 2);
    CHECK((stock[0].flags & mm6r::rules::kIdentified) != 0);
    // A kind of nothing: the place stays empty.
    const mm6r::rules::HouseGoods none{.level = 2, .kinds = {{1, 1, 1, 1}}, .picks = {}};
    CHECK(shopStock(rules, armor, none, tables, first)[0].number == 0);
    // A general store's picks: an item, or 0 for one of the random kinds.
    mm6r::rules::ShopKind general;
    general.type = "General Store";
    general.goods = 2;
    const mm6r::rules::HouseGoods picks{.level = 1, .kinds = {}, .picks = {0, 7}};
    std::size_t call = 0;
    const mm6r::rules::Random second = [&call](std::size_t count) { return (call++ == 0 ? 1 : 0) % count; };
    const auto store = shopStock(rules, general, picks, tables, second);
    CHECK(store[0].number == 7);
    CHECK(store[1].number == 2); // a cap: the random kind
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
    // The Initiate Guild of the Elements sells the first four of each (read from the exe).
    CHECK(rules.guilds.spellsSold.at(137) == 4);
    const auto stock = guildStock(rules.guilds, *element, 137, items, random);
    REQUIRE(stock.size() == 12);
    CHECK(stock[0].number == 300);
    CHECK(stock[1].number == 311);
    CHECK(stock[2].number == 303);
    for (const auto& book : stock) {
        CHECK(book.number != 305); // Fireball is of level 6
    }
    CHECK(guildStock(rules.guilds, *element, 1, items, random).empty());
}
