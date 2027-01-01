#include "mm6r/data/item_table.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/spells.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>

using mm6r::rules::Mastery;
using mm6r::rules::Reading;

namespace {

std::string mm6Text() {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

} // namespace

TEST_CASE("spells: a spellbook teaches the spell of its Mod1") {
    mm6r::data::Item book;
    book.mod1 = "S13";
    book.equipStat = "Book";
    CHECK(mm6r::rules::bookSpell(book) == 13);
    mm6r::data::Item scroll;
    scroll.mod1 = "S13";
    scroll.equipStat = "Sscroll";
    CHECK_FALSE(mm6r::rules::bookSpell(scroll).has_value());
    mm6r::data::Item sword;
    sword.mod1 = "3d3";
    CHECK_FALSE(mm6r::rules::bookSpell(sword).has_value());
}

TEST_CASE("spells: reading a book teaches its spell to one with the school's skill") {
    const auto text = mm6Text();
    const auto rules = mm6r::rules::parseCharacterRules(text, "mm6.json").value();
    const auto shops = mm6r::rules::parseShopRules(text, "mm6.json").value();
    mm6r::rules::Character c;
    c.skills.resize(rules.skills.size());
    // Static Charge (13) is of air, the second school.
    CHECK(readBook(c, rules, shops.guilds, 13) == Reading::NoSkill);
    c.skills[static_cast<std::size_t>(rules.skillIndex("air"))] = {.level = 1, .mastery = Mastery::Basic};
    CHECK(readBook(c, rules, shops.guilds, 13) == Reading::Learned);
    REQUIRE(c.spells.size() >= 13);
    CHECK(c.spells[12] == 1);
    CHECK(readBook(c, rules, shops.guilds, 13) == Reading::Known);
    CHECK(readBook(c, rules, shops.guilds, 1) == Reading::NoSkill); // fire
}

TEST_CASE("spells: a book's standing to a character: known, learnable, after the skill, never") {
    using mm6r::rules::BookStanding;
    const auto text = mm6Text();
    const auto rules = mm6r::rules::parseCharacterRules(text, "mm6.json").value();
    const auto shops = mm6r::rules::parseShopRules(text, "mm6.json").value();
    // A class that may have Air and one that may not.
    std::optional<std::size_t> airy;
    std::optional<std::size_t> earthbound;
    for (std::size_t i = 0; i < rules.classes.size(); ++i) {
        const bool may = rules.access(rules.classes[i], "air") != mm6r::rules::SkillAccess::None;
        (may ? airy : earthbound) = (may ? airy : earthbound).value_or(i);
    }
    REQUIRE(airy.has_value());
    REQUIRE(earthbound.has_value());
    mm6r::rules::Character c;
    c.skills.resize(rules.skills.size());
    c.classLine = *airy;
    CHECK(bookStanding(c, rules, shops.guilds, 13) == BookStanding::NeedsSkill);
    c.skills[static_cast<std::size_t>(rules.skillIndex("air"))] = {.level = 1, .mastery = Mastery::Basic};
    CHECK(bookStanding(c, rules, shops.guilds, 13) == BookStanding::Learnable);
    CHECK(readBook(c, rules, shops.guilds, 13) == Reading::Learned);
    CHECK(bookStanding(c, rules, shops.guilds, 13) == BookStanding::Known);
    c.classLine = *earthbound;
    c.skills = std::vector<mm6r::rules::SkillLevel>(rules.skills.size());
    CHECK(bookStanding(c, rules, shops.guilds, 13) == BookStanding::Known); // known stays known
    CHECK(bookStanding(c, rules, shops.guilds, 14) == BookStanding::Never);
    CHECK(bookStanding(c, rules, shops.guilds, 0) == BookStanding::Never);
}

TEST_CASE("spells: who may use an item: a skill's now or once learnt, a book's, none for a free one") {
    using mm6r::rules::UserOfItem;
    const auto text = mm6Text();
    const auto rules = mm6r::rules::parseCharacterRules(text, "mm6.json").value();
    const auto shops = mm6r::rules::parseShopRules(text, "mm6.json").value();
    // A class that may have Sword and Air, and one that may have neither.
    std::optional<std::size_t> able;
    std::optional<std::size_t> unable;
    for (std::size_t i = 0; i < rules.classes.size(); ++i) {
        const bool sword = rules.access(rules.classes[i], "sword") != mm6r::rules::SkillAccess::None;
        const bool air = rules.access(rules.classes[i], "air") != mm6r::rules::SkillAccess::None;
        if (sword && air && !able) {
            able = i;
        }
        if (!sword && !air && !unable) {
            unable = i;
        }
    }
    REQUIRE(able.has_value());
    REQUIRE(unable.has_value());
    std::vector<mm6r::rules::Character> party(3);
    for (auto& c : party) {
        c.skills.resize(rules.skills.size());
        c.classLine = *able;
    }
    party[0].skills[static_cast<std::size_t>(rules.skillIndex("sword"))] = {.level = 1,
                                                                            .mastery = Mastery::Basic};
    party[0].skills[static_cast<std::size_t>(rules.skillIndex("air"))] = {.level = 1,
                                                                          .mastery = Mastery::Basic};
    party[2].classLine = *unable;
    const std::span<const mm6r::rules::Character> all(party);

    mm6r::data::Item sword;
    sword.equipStat = "Weapon";
    sword.skillGroup = "Sword";
    CHECK(itemUses(sword, all, rules, shops.guilds) ==
          std::vector<UserOfItem>{UserOfItem::Now, UserOfItem::OnceLearnt, UserOfItem::Never});

    mm6r::data::Item book;
    book.equipStat = "Book";
    book.skillGroup = "Misc";
    book.mod1 = "S13"; // Static Charge, of air
    CHECK(itemUses(book, all, rules, shops.guilds) ==
          std::vector<UserOfItem>{UserOfItem::Now, UserOfItem::OnceLearnt, UserOfItem::Never});
    party[0].spells.resize(13);
    party[0].spells[12] = 1; // known: no use of it
    CHECK(itemUses(book, all, rules, shops.guilds) ==
          std::vector<UserOfItem>{UserOfItem::Never, UserOfItem::OnceLearnt, UserOfItem::Never});

    mm6r::data::Item boots;
    boots.equipStat = "Boots";
    boots.skillGroup = "Misc";
    CHECK_FALSE(itemUses(boots, all, rules, shops.guilds).has_value());
    mm6r::data::Item berry;
    berry.equipStat = "Reagent";
    berry.skillGroup = "Misc";
    CHECK_FALSE(itemUses(berry, all, rules, shops.guilds).has_value());
    mm6r::data::Item club;
    club.equipStat = "Weapon";
    club.skillGroup = "Club";
    CHECK_FALSE(itemUses(club, all, rules, shops.guilds).has_value());
}
