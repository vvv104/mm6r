#include "mm6r/data/item_table.h"
#include "mm6r/game/party.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/party_creation.h"
#include "mm6r/ui/party_model.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

TEST_CASE("partyBindings gives the portraits and bars of the party") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto rules = mm6r::rules::parseCharacterRules(text, "mm6.json").value();
    const auto creation = mm6r::rules::parsePartyCreation(text, "mm6.json").value();
    const mm6r::data::ItemTable items;
    mm6r::game::Party party;
    auto& c = party.characters[1];
    c.name = "Bo";
    c.face = 9;
    c.classLine = 1; // a Cleric: 20 HP and 10 SP at level 0 with effects of 0
    c.level = 1;
    c.statistics = {13, 13, 13, 13, 13, 13, 13};
    c.hitPoints = 11;
    c.spellPoints = 13;
    const auto bind = mm6r::ui::partyBindings(rules, items, party, creation, 1, 20); // born in year 0: young
    const auto get = [&](const char* path) { return bind(path).value_or("<none>"); };
    CHECK(get("party.1.present") == "1");
    CHECK(get("party.1.face") == "girlb01");
    CHECK(std::stof(get("party.1.hp")) == doctest::Approx(0.5f)); // 11 of 22
    CHECK(get("party.1.hp.state") == "half");
    CHECK(std::stof(get("party.1.sp")) == doctest::Approx(1.0f)); // 13 of 13
    CHECK(get("party.1.selected") == "1");
    CHECK(get("party.0.present") == "<none>");
}

TEST_CASE("alarmGem is the gem of the party's alarm at a face, clear while the character recovers") {
    using mm6r::ui::alarmGem;
    CHECK(alarmGem(false, "safe") == "gem_emerald.png");
    CHECK(alarmGem(false, "near") == "gem_topaz.png");
    CHECK(alarmGem(false, "close") == "gem_ruby.png");
    CHECK(alarmGem(true, "close") == "gem_clear.png");
}
