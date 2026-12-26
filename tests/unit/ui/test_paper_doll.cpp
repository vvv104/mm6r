#include "mm6r/data/item_table.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/character.h"
#include "mm6r/ui/paper_doll.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>
#include <vector>

using mm6r::rules::EquipmentSlot;
using mm6r::ui::DollLayer;

namespace {

std::string dollText() {
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "paper_doll.json", std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Items of our own: number, picture, equip stat, skill group, place on the doll.
mm6r::data::ItemTable itemsOf(const std::vector<std::string>& rows) {
    std::string text =
        "Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\tm\td\tu\tn\ts\tX\tY\r\n";
    for (const auto& row : rows) {
        text += row + "\r\n";
    }
    return mm6r::data::ItemTable::parse(mm6r::data::TabTable::parse(text, "ITEMS.TXT").value());
}

std::string row(int number, const char* picture, const char* stat, const char* skill, int x, int y) {
    return std::format("{}\t{}\tn\t1\t{}\t{}\t0\t0\t0\t0\tu\t0\t0\t{}\t{}", number, picture, stat, skill, x,
                       y);
}

void wear(mm6r::rules::Character& c, EquipmentSlot slot, std::int32_t number) {
    c.items.push_back({.number = number});
    c.equipment.at(static_cast<std::size_t>(slot)) = static_cast<std::int32_t>(c.items.size());
}

std::vector<std::string> pictures(const std::vector<DollLayer>& layers) {
    std::vector<std::string> out;
    out.reserve(layers.size());
    for (const auto& layer : layers) {
        out.push_back(layer.picture);
    }
    return out;
}

} // namespace

TEST_CASE("parsePaperDoll reads ui/paper_doll.json, read from the exe") {
    const auto doll = mm6r::ui::parsePaperDoll(dollText(), "paper_doll.json");
    REQUIRE(doll.ok());
    const auto& d = doll.value();
    REQUIRE(d.bodies.size() == 12);
    // Measured on the original's window before: the 8th body's free arm at 585, 104.
    CHECK(d.bodies[7].arm1 == "mlharm1");
    CHECK(d.bodies[7].arm1At == mm6r::IVec2(585, 104));
    CHECK(d.armor.size() == 13);
    CHECK(d.rings.size() == 6);
    // The view of the rings: its back's mesh in parts over the doll's window.
    REQUIRE_FALSE(d.ringBackPieces.empty());
    CHECK(d.ringBackPieces[0].at == mm6r::IVec2(485, 11));
    CHECK_FALSE(d.offHandAt.empty());
    CHECK_FALSE(mm6r::ui::parsePaperDoll(R"({"bodies": []})", "a.json").ok());
}

TEST_CASE("the doll draws as the exe: the bow behind, the hand over the weapon, the free arm by the grip") {
    mm6r::ui::PaperDoll d;
    d.bodies.push_back(
        {.body = "bod", .at = {1, 1}, .arm1 = "arm1", .arm1At = {2, 2}, .arm2 = "arm2", .arm2At = {3, 3}});
    d.armor.push_back({.body = "chnbod",
                       .at = {4, 4},
                       .arm1 = "chnarm1",
                       .arm1At = {5, 5},
                       .arm2 = "chnarm2",
                       .arm2At = {}});
    d.armorItems[71] = 0;
    d.cloakOther = "cape";
    d.twoHandedStat = "Weapon2";
    d.twoHandedAlone = "Spear";
    d.offHandSkills = {"Dagger"};
    d.offHandAt[15] = {7, 7};
    d.offHand = "rthand";
    d.hand = "lefthand";
    d.magnifier = "magnif";
    d.ringBack = "backhand";
    d.ringBackPieces = {{.crop = {1, 28, 150, 20}, .at = {482, 8}},
                        {.crop = {1, 28, 150, 307}, .at = {482, 28}}};
    d.ringClose = "guy";
    d.rings.at(0) = {9, 9};
    const auto items =
        itemsOf({row(1, "sword", "Weapon", "Sword", 10, 10), row(15, "dagger", "Weapon", "Dagger", 11, 11),
                 row(47, "bow", "Missile", "Bow", 12, 12), row(61, "staff", "Weapon2", "Staff", 13, 13),
                 row(71, "chain", "Armor", "Chain", 14, 14), row(84, "shield", "Shield", "Shield", 15, 15),
                 row(137, "ring", "Ring", "Misc", 16, 16)});

    mm6r::rules::Character c;
    wear(c, EquipmentSlot::MainHand, 1);
    wear(c, EquipmentSlot::Bow, 47);
    wear(c, EquipmentSlot::Armor, 71);
    wear(c, EquipmentSlot::OffHand, 84);
    wear(c, EquipmentSlot::Ring1, 137);
    const auto one = mm6r::ui::dollLayers(d, c, items, false);
    CHECK(pictures(one) == std::vector<std::string>{"bow", "bod", "chnbod", "chnbod", "arm1", "sword",
                                                    "chnarm1", "shield", "lefthand", "magnif"});
    CHECK(one[5].slot == EquipmentSlot::MainHand);
    CHECK(one[5].at == mm6r::IVec2(10, 10));

    // A dagger in the other hand at its own place and the hand over it.
    c.items[3].number = 15;
    const auto dagger = mm6r::ui::dollLayers(d, c, items, false);
    CHECK(dagger[7].picture == "dagger");
    CHECK(dagger[7].at == mm6r::IVec2(7, 7));
    CHECK(dagger[8].picture == "rthand");

    // Both hands on a staff: the arm on it after the weapon, the armour's in that pose.
    c.items[0].number = 61;
    c.equipment.at(static_cast<std::size_t>(EquipmentSlot::OffHand)) = 0;
    const auto staff = mm6r::ui::dollLayers(d, c, items, false);
    CHECK(pictures(staff) == std::vector<std::string>{"bow", "bod", "chnbod", "chnbod", "staff", "arm2",
                                                      "chnarm2", "lefthand", "magnif"});

    // The view of the rings instead of the magnifier.
    const auto rings = mm6r::ui::dollLayers(d, c, items, true);
    REQUIRE(rings.size() >= 4);
    // Its back in its parts, each with its crop.
    CHECK(rings[rings.size() - 4].picture == "backhand");
    CHECK(rings[rings.size() - 4].at == mm6r::IVec2(482, 8));
    CHECK(rings[rings.size() - 4].crop == std::array<int, 4>{1, 28, 150, 20});
    CHECK(rings[rings.size() - 3].picture == "backhand");
    CHECK(rings[rings.size() - 3].crop == std::array<int, 4>{1, 28, 150, 307});
    CHECK(rings.back().picture == "ring");
    CHECK(rings.back().at == mm6r::IVec2(9, 9));
    CHECK(rings.back().slot == EquipmentSlot::Ring1);
}
