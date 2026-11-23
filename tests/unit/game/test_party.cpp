#include "mm6r/data/party_save.h"
#include "mm6r/game/party.h"
#include "mm6r/rules/classes.h"

#include <doctest/doctest.h>

#include <array>
#include <filesystem>
#include <ostream>

TEST_CASE("importParty takes the characters, gold and food of a save") {
    const auto rules =
        mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    mm6r::data::SavedParty saved;
    saved.gold = 200;
    saved.bankGold = 50;
    saved.food = 7;
    const std::array<const char*, 4> names = {"Ann", "Bo", "Cy", "Di"};
    for (std::size_t i = 0; i < saved.characters.size(); ++i) {
        saved.characters[i].name = names[i];
        saved.characters[i].classIndex = static_cast<std::uint8_t>(3 * i);
        saved.characters[i].levelBase = 1;
    }
    const auto party = mm6r::game::importParty(saved, rules);
    REQUIRE(party.ok());
    CHECK(party.value().gold == 200);
    CHECK(party.value().bankGold == 50);
    CHECK(party.value().food == 7);
    CHECK(party.value().characters[3].name == "Di");
    CHECK(rules.classes[party.value().characters[3].classLine].key == "paladin");
    saved.characters[1].classIndex = 40;
    CHECK_FALSE(mm6r::game::importParty(saved, rules).ok());
}
