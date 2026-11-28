#include "mm6r/ui/character_card.h"

#include <doctest/doctest.h>

#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

using mm6r::ui::CharacterCard;

namespace {

using Values = std::map<std::string, std::string, std::less<>>;

// The bindings of `values`, which outlive them.
mm6r::ui::Bindings bindings(const Values& values) {
    return [&values](std::string_view path) -> std::optional<std::string> {
        if (const auto found = values.find(path); found != values.end()) {
            return found->second;
        }
        return std::nullopt;
    };
}

Values roderick() {
    return {{"global.47", "Condition"},
            {"global.108", "Hit Points"},
            {"global.153", "None"},
            {"global.172", "Quick Spell"},
            {"global.212", "Spell Points"},
            {"global.450", "Active Spells: %s"},
            {"title", "Roderick the Paladin"},
            {"hp.now", "20"},
            {"hp.base", "25"},
            {"hp.state", "lower"},
            {"sp.now", "4"},
            {"sp.base", "4"},
            {"sp.state", "same"},
            {"condition", "Weak"},
            {"quickSpell", "None"}};
}

} // namespace

TEST_CASE("characterCard: the lines of a portrait's card, the current points and the condition coloured") {
    const auto values = roderick();
    const auto card = mm6r::ui::characterCard(bindings(values), "mild", "face01");
    CHECK(card.face == "face01");
    CHECK(card.title == "Roderick the Paladin");
    REQUIRE(card.lines.size() == 4);
    REQUIRE(card.lines[0].size() == 3);
    CHECK(card.lines[0][0].text == "Hit Points : ");
    CHECK(card.lines[0][0].colour.empty());
    CHECK(card.lines[0][1].text == "20");
    CHECK(card.lines[0][1].colour == "lower");
    CHECK(card.lines[0][2].text == " / 25");
    CHECK(card.lines[1][0].text == "Spell Points : ");
    CHECK(card.lines[1][1].colour.empty()); // full: the font's own
    REQUIRE(card.lines[2].size() == 2);
    CHECK(card.lines[2][0].text == "Condition: ");
    CHECK(card.lines[2][1].text == "Weak");
    CHECK(card.lines[2][1].colour == "mild");
    REQUIRE(card.lines[3].size() == 1);
    CHECK(card.lines[3][0].text == "Quick Spell: None");
    CHECK(card.activeSpells == "Active Spells: None");
    CHECK(card.spells.empty());
}

TEST_CASE("cardInk: the colours of the exe by their keys") {
    using mm6r::ui::cardInk;
    CHECK(cardInk("higher") == 0x00FF00FFU);
    CHECK(cardInk("lower") == 0xFFFF64FFU);
    CHECK(cardInk("low") == 0xFF0000FFU);
    CHECK(cardInk("mild") == 0x00FF00FFU);
    CHECK(cardInk("serious") == 0xE1CD23FFU);
    CHECK(cardInk("grave") == 0xFF2300FFU);
    CHECK(cardInk("") == 0xFFFFFFFFU);
}

TEST_CASE("characterCard: a good condition in the font's own colour") {
    auto values = roderick();
    values["condition"] = "Good";
    const auto card = mm6r::ui::characterCard(bindings(values), "", "face01");
    CHECK(card.lines[2][1].text == "Good");
    CHECK(card.lines[2][1].colour.empty());
}
