#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/data/item_table.h"
#include "mm6r/data/numbered_text.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/character.h"
#include "mm6r/ui/item_card.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>

using mm6r::ui::ItemCard;

namespace {

mm6r::data::NumberedText global() {
    return mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse(
            "11\tArmor\r\n18\tAttack\r\n32\tBroken Item\r\n53\tDamage\r\n203\tShoot\r\n"
            "210\tSpecial\r\n232\tNot Identified\r\n463\tType: %s\r\n"
            "464\tCharges\r\n465\tValue\r\n",
            "GLOBAL.TXT")
            .value());
}

mm6r::data::Item kind(std::string equip, std::string mod1, int mod2) {
    mm6r::data::Item item;
    item.number = 1;
    item.picture = "pic";
    item.name = "Thing";
    item.unidentifiedName = "Kind";
    item.equipStat = std::move(equip);
    item.mod1 = std::move(mod1);
    item.mod2 = mod2;
    item.notes = "Some notes.";
    item.difficulty = 1;
    return item;
}

} // namespace

TEST_CASE("itemCard: a weapon's attack and damage, its bonus, notes and value") {
    const auto text = global();
    mm6r::data::StandardBonusTable standard;
    standard.bonuses.push_back({.statistic = "Might", .suffix = "of Might", .chance = {}});
    const mm6r::ui::ItemCardTexts texts{.global = &text, .standard = &standard, .special = nullptr};
    mm6r::rules::CharacterItem item{
        .number = 1, .bonus = 1, .bonusStrength = 3, .flags = mm6r::rules::kIdentified};
    const auto card = mm6r::ui::itemCard(item, kind("Weapon", "3d3", 2), "Thing of Might", 350, texts);
    CHECK(card.state == ItemCard::State::Identified);
    CHECK(card.picture == "pic");
    CHECK(card.title == "Thing of Might");
    REQUIRE(card.lines.size() == 3);
    CHECK(card.lines[0] == "Type: Kind");
    CHECK(card.lines[1] == "Attack: +2   Damage: 3d3 +2");
    CHECK(card.lines[2] == "Special: Might +3");
    CHECK(card.notes == "Some notes.");
    CHECK(card.value == "Value: 350");
    // A bow shoots; without a bonus to damage none is written.
    const auto bow = mm6r::ui::itemCard({.number = 1, .flags = mm6r::rules::kIdentified},
                                        kind("Missile", "5d2", 0), "Bow", 100, texts);
    REQUIRE(bow.lines.size() == 2);
    CHECK(bow.lines[1] == "Shoot: +0   Damage: 5d2");
}

TEST_CASE("itemCard: armor's class, a special bonus, a wand's charges") {
    const auto text = global();
    mm6r::data::SpecialBonusTable special;
    special.bonuses.push_back({.description = "+10 to all.",
                               .suffix = "of Gods",
                               .chance = {},
                               .value = {},
                               .worth = 0,
                               .level = 'A'});
    const mm6r::ui::ItemCardTexts texts{.global = &text, .standard = nullptr, .special = &special};
    const auto shield = mm6r::ui::itemCard({.number = 1, .special = 1, .flags = mm6r::rules::kIdentified},
                                           kind("Shield", "6", 1), "Shield of Gods", 900, texts);
    REQUIRE(shield.lines.size() == 3);
    CHECK(shield.lines[1] == "Armor: +7");
    CHECK(shield.lines[2] == "Special: +10 to all.");
    // A ring of no armor class writes none.
    const auto ring = mm6r::ui::itemCard({.number = 1, .flags = mm6r::rules::kIdentified},
                                         kind("Ring", "0", 0), "Ring", 100, texts);
    CHECK(ring.lines.size() == 1);
    const auto wand = mm6r::ui::itemCard({.number = 1, .charges = 12, .flags = mm6r::rules::kIdentified},
                                         kind("WeaponW", "S2", 50), "Wand", 100, texts);
    REQUIRE(wand.lines.size() == 2);
    CHECK(wand.lines[1] == "Charges: 12");
}

TEST_CASE("itemCard: gold is its name and amount; broken or not identified says only that") {
    const auto text = global();
    const mm6r::ui::ItemCardTexts texts{.global = &text, .standard = nullptr, .special = nullptr};
    const auto gold = mm6r::ui::itemCard({.number = 1, .special = 250, .flags = mm6r::rules::kIdentified},
                                         kind("Gold", "0", 0), "Gold", 250, texts);
    CHECK(gold.lines.size() == 1); // its type
    CHECK(gold.value == "Value: 250");
    const auto unknown = mm6r::ui::itemCard({.number = 1}, kind("Weapon", "3d3", 0), "Kind", 50, texts);
    CHECK(unknown.state == ItemCard::State::NotIdentified);
    CHECK(unknown.status == "Not Identified");
    CHECK(unknown.lines.empty());
    CHECK(unknown.notes.empty());
    const auto broken = mm6r::ui::itemCard({.number = 1, .flags = mm6r::rules::kBroken},
                                           kind("Weapon", "3d3", 0), "Kind", 50, texts);
    CHECK(broken.state == ItemCard::State::Broken);
    CHECK(broken.status == "Broken Item");
}
