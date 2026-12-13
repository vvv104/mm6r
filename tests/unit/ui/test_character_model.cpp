#include "mm6r/data/item_table.h"
#include "mm6r/data/numbered_text.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/ui/character_model.h"
#include "mm6r/ui/coloured_text.h"
#include "mm6r/ui/layout.h"
#include "mm6r/ui/strings.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>
#include <vector>

using mm6r::rules::Character;
using mm6r::rules::Statistic;
using mm6r::ui::characterBindings;
using mm6r::ui::CharacterTexts;

TEST_CASE("characterBindings gives the texts and numbers of the character window") {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    const auto items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("1\ta\tBlade\t1\tWeapon\tSword\t3d3\t0\r\n", "ITEMS.TXT").value());
    const auto global = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("98\tGood\r\n153\tNone\r\n241\tWeak\r\n144\tMight\r\n429\t%s the %s\r\n",
                                    "G")
            .value());
    // Kept as a result: GCC 15 at -O3 takes the copy out of a temporary for a
    // free of an object never allocated (-Wfree-nonheap-object).
    const auto parsed = mm6r::ui::Strings::parse(R"({"character": {"notAvailable": "N/A"}})", "en.json");
    REQUIRE(parsed.ok());
    const auto& strings = parsed.value();
    CharacterTexts texts{
        .global = &global, .classNames = {}, .strings = &strings, .awards = nullptr, .awardColours = {}};
    texts.classNames.assign(18, "");
    texts.classNames[9] = "Paladin";
    texts.classNames[10] = "Crusader";

    Character c;
    c.name = "Roderick";
    c.classLine = 3;
    c.statistics = {17, 5, 15, 15, 15, 13, 6};
    c.statisticBonuses[static_cast<std::size_t>(Statistic::Might)] = 3;
    c.skills.resize(rules.skills.size());
    c.skills[static_cast<std::size_t>(rules.skillIndex("sword"))] = {.level = 1,
                                                                     .mastery = mm6r::rules::Mastery::Basic};
    c.items.push_back({.number = 1});
    c.equipment[static_cast<std::size_t>(mm6r::rules::EquipmentSlot::MainHand)] = 1;
    c.hitPoints = 20;
    c.spellPoints = 7;
    c.birthYear = 1139;
    c.experience = 290;
    const auto bind = characterBindings(rules, items, c, 1165, texts, 25);
    const auto get = [&](const char* path) { return bind(path).value_or("<none>"); };
    CHECK(get("title") == "Roderick the Paladin");
    CHECK(get("awards.count") == "0"); // no table given
    CHECK(get("global.144") == "Might");
    CHECK(get("stat.might.now") == "20");
    CHECK(get("stat.might.base") == "17");
    CHECK(get("stat.might.state") == "higher");
    CHECK(get("stat.luck.state") == "same");
    CHECK(get("hp.now") == "20");
    CHECK(get("hp.base") == "31"); // 25 + 3 × (1 + 1)
    CHECK(get("hp.state") == "lower");
    CHECK(get("age.now") == "26");
    CHECK(get("experience") == "290");
    CHECK(get("condition") == "Good");
    CHECK(get("condition.state") == "good");
    CHECK(get("quickSpell") == "None");
    CHECK(get("attack") == "+2");
    CHECK(get("damage") == "6 - 12"); // 3d3 and Might 20
    CHECK(get("shoot") == "+1");
    CHECK(get("shootDamage") == "N/A");
    CHECK(get("skills.weapons.0.skill") == std::to_string(rules.skillIndex("sword")));
    // The colours of a skill and of the points, read from the exe.
    auto raising = c;
    auto& raised = raising.skills.at(static_cast<std::size_t>(rules.skillIndex("sword")));
    const auto shown = [&](const char* path, const char* pointed) {
        auto with = texts;
        with.pointedSkill = pointed;
        return characterBindings(rules, items, raising, 1165, with, 25)(path).value_or("<none>");
    };
    raising.skillPoints = raised.level;
    CHECK(shown("skills.weapons.0.state", "").empty());
    CHECK(shown("skills.weapons.0.state", "weapons.0") == "pointed");
    raising.skillPoints = raised.level + 1;
    CHECK(shown("skills.weapons.0.state", "") == "raise");
    CHECK(shown("skills.weapons.0.state", "weapons.0") == "pointedRaise");
    CHECK(shown("skillPoints", "") == mm6r::ui::coloured(std::to_string(raised.level + 1), 0x00FF00FF));
    raising.skillPoints = 0;
    CHECK(shown("skillPoints", "") == "0");
    CHECK_FALSE(bind("nothing").has_value());
    CHECK(get("doll.count") == "0"); // no doll given

    mm6r::ui::PaperDoll paper;
    paper.bodies.push_back({.body = "mlabod",
                            .at = {495, 52},
                            .arm1 = "mlaarm1",
                            .arm1At = {587, 106},
                            .arm2 = "",
                            .arm2At = {}});
    paper.hand = "lefthand";
    paper.magnifier = "magnif-b";
    texts.doll = &paper;
    const auto doll = characterBindings(rules, items, c, 1165, texts, 25);
    CHECK(doll("doll.0.icon").value_or("") == "mlabod");
    CHECK(doll("doll.0.at").value_or("") == "495,52");
    CHECK(doll("doll.1.icon").value_or("") == "mlaarm1");
    // The worn sword, not identified, is tinted as in the bag; the body not.
    CHECK_FALSE(doll("doll.0.state").has_value());
    bool sword = false;
    for (int n = 0; doll(std::format("doll.{}.icon", n)); ++n) {
        if (doll(std::format("doll.{}.state", n)).value_or("") == "unidentified") {
            sword = true;
        }
    }
    CHECK(sword);
    texts.doll = nullptr;

    c.hitPoints = 7; // under a quarter of 31
    c.tier = 1;
    c.conditions[1] = 1; // weak
    const auto weak = characterBindings(rules, items, c, 1165, texts, 25);
    CHECK(weak("hp.state").value_or("") == "low");
    CHECK(weak("condition").value_or("") == "Weak");
    CHECK(weak("condition.state").value_or("") == "bad");
    CHECK(weak("class").value_or("") == "Crusader");
}

TEST_CASE("characterBindings lists the awards a character has, by their bits") {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    const auto items = mm6r::data::ItemTable::parse(mm6r::data::TabTable::parse("", "ITEMS.TXT").value());
    const auto awards = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("A Bit\tAwards\r\n1\tReturned the Prince\r\n64\tJoined the Elemental "
                                    "Guild\r\n65\tJoined the Self Guild\r\n",
                                    "Awards.txt")
            .value());
    CharacterTexts texts{
        .global = nullptr, .classNames = {}, .strings = nullptr, .awards = nullptr, .awardColours = {}};
    texts.awards = &awards;
    Character c;
    c.awards[65 / 8] |= 0x80U >> (65 % 8);
    c.awards[64 / 8] |= 0x80U >> (64 % 8);
    const auto bind = characterBindings(rules, items, c, 1165, texts, 25);
    CHECK(bind("awards.count").value_or("") == "2");
    CHECK(bind("awards.0").value_or("") == "Joined the Elemental Guild");
    CHECK(bind("awards.1").value_or("") == "Joined the Self Guild");
    CHECK_FALSE(bind("awards.2").has_value());
    CHECK_FALSE(bind("awards.0.color").has_value()); // no colours given
}

TEST_CASE("characterBindings colours each award's line by its number, as the exe") {
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "awards.json", std::ios::binary);
    const std::string json{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto colours = mm6r::ui::parseAwardColours(json, "awards.json");
    REQUIRE(colours.ok());
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    const auto items = mm6r::data::ItemTable::parse(mm6r::data::TabTable::parse("", "ITEMS.TXT").value());
    const auto awards = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("A Bit\tAwards\r\n1\tA\r\n64\tB\r\n85\tC\r\n", "Awards.txt").value());
    CharacterTexts texts{
        .global = nullptr, .classNames = {}, .strings = nullptr, .awards = &awards, .awardColours = {}};
    texts.awardColours = colours.value();
    Character c;
    for (const std::size_t bit : {1U, 64U, 85U}) {
        c.awards[bit / 8] |= 0x80U >> (bit % 8);
    }
    const auto bind = characterBindings(rules, items, c, 1165, texts, 25);
    // Below 8, from 64 to 80, past 80: three colours of the exe's six.
    const auto first = bind("awards.0.color").value_or("");
    const auto second = bind("awards.1.color").value_or("");
    const auto third = bind("awards.2.color").value_or("");
    CHECK(mm6r::ui::parseColor(first).has_value());
    CHECK(first != second);
    CHECK(second != third);
    CHECK(second == colours.value()[4].colour);
    CHECK(third == colours.value().back().colour);
    CHECK_FALSE(
        mm6r::ui::parseAwardColours(R"({"colours": [{"below": 8, "colour": "#FFFFFF"}]})", "a.json").ok());
}

TEST_CASE("colourOf picks the colour named by a binding") {
    const auto node = mm6r::ui::parseLayout(R"({"type": "label", "color": "#FFFFFF", "colorFrom": "x.state",
                                  "colors": {"low": "#FF0000"}})",
                                            "n.json")
                          .value();
    const auto with = [](const char* value) -> mm6r::ui::Bindings {
        return [value](std::string_view) { return std::optional<std::string>(value); };
    };
    CHECK(mm6r::ui::colourOf(node, with("low")) == 0xFF0000FFU);
    CHECK(mm6r::ui::colourOf(node, with("#00FF00")) == 0x00FF00FFU);
    CHECK(mm6r::ui::colourOf(node, with("same")) == 0xFFFFFFFFU);
    CHECK(mm6r::ui::parseLayout(R"({"colors": {"low": "red"}})", "n.json").error().context ==
          "n.json: colors.low");
}

TEST_CASE("the layouts of ui/layouts read") {
    int read = 0;
    for (const auto& file : std::filesystem::directory_iterator(MM6R_UI_DIR "/layouts")) {
        std::ifstream in(file.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        const auto layout = mm6r::ui::parseLayout(text, file.path().filename().string());
        CAPTURE(file.path().filename().string());
        CHECK(layout.ok());
        ++read;
    }
    CHECK(read > 0);
    CHECK(mm6r::ui::Strings::load(MM6R_LANG_DIR "/en.json").ok());
}

namespace {

void dollNodes(const mm6r::ui::Node& node, std::vector<const mm6r::ui::Node*>& out) {
    if (node.imageFrom.starts_with("doll.")) {
        out.push_back(&node);
    }
    for (const auto& child : node.children) {
        dollNodes(child, out);
    }
}

} // namespace

TEST_CASE("every page of the character draws the whole paper doll, its index 0 clear") {
    for (const char* page : {"stats", "skills", "inventory", "awards"}) {
        const auto name = std::string("character_") + page + ".json";
        CAPTURE(name);
        std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "layouts" / name, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        const auto layout = mm6r::ui::parseLayout(text, name);
        REQUIRE(layout.ok());
        std::vector<const mm6r::ui::Node*> nodes;
        dollNodes(layout.value(), nodes);
        REQUIRE(nodes.size() == 26);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            CAPTURE(i);
            CHECK(nodes[i]->imageFrom == "doll." + std::to_string(i) + ".icon");
            CHECK(nodes[i]->offsetFrom == "doll." + std::to_string(i) + ".at");
            CHECK(nodes[i]->colorKey);
            CHECK(nodes[i]->colorFrom == "doll." + std::to_string(i) + ".state");
            CHECK(nodes[i]->colors.size() == 2);
        }
    }
}

TEST_CASE("characterBindings tells what of the bag is broken or not identified") {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    const auto items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("1\ta\tBlade\t1\tWeapon\tSword\t3d3\t0\r\n", "ITEMS.TXT").value());
    const CharacterTexts texts{
        .global = nullptr, .classNames = {}, .strings = nullptr, .awards = nullptr, .awardColours = {}};
    Character c;
    c.items = {{.number = 1, .flags = mm6r::rules::kIdentified | mm6r::rules::kBroken},
               {.number = 1, .flags = 0},
               {.number = 1, .flags = mm6r::rules::kIdentified}};
    c.inventory[0] = 1;
    c.inventory[1] = 2;
    c.inventory[2] = 3;
    const auto bind = characterBindings(rules, items, c, 1165, texts, 25);
    CHECK(bind("inventory.0.state").value_or("?") == "broken");
    CHECK(bind("inventory.1.state").value_or("?") == "unidentified");
    CHECK(bind("inventory.2.state").value_or("?").empty());
}
