#include "mm6r/data/numbered_text.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/party_creation.h"
#include "mm6r/ui/creation_model.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

TEST_CASE("creationBindings gives what the creation screen shows") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto rules = mm6r::rules::parseCharacterRules(text, "mm6.json").value();
    const auto creation = mm6r::rules::parsePartyCreation(text, "mm6.json").value();
    const auto global = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("153\tNone\r\n272\tSword\r\n289\tSpirit Magic\r\n273\tDagger\r\n", "G")
            .value());
    std::vector<std::string> classNames(18);
    classNames[0] = "Knight";
    classNames[9] = "Paladin";
    mm6r::rules::PartyCreation party(rules, creation, {"Ann", "Bo", "Cy", "Di"});
    party.lower(0, mm6r::rules::Statistic::Might);
    party.raise(1, mm6r::rules::Statistic::Might);
    party.lower(0, mm6r::rules::Statistic::Intellect);
    const auto bind = mm6r::ui::creationBindings(party, rules, creation, global, classNames,
                                                 {.character = 0, .statistic = 2},
                                                 {.frame = 20, .selection = "aframe3", .pressed = "ok"});
    const auto get = [&](const char* path) { return bind(path).value_or("<none>"); };
    CHECK(get("creation.0.face") == "ccmalea");
    CHECK(get("creation.0.frame") == "aframe3");
    CHECK(get("creation.1.frame").empty());
    CHECK(get("upper.153") == "NONE");
    CHECK(get("creation.sky.0") == "20,2");
    CHECK(get("creation.sky.1") == "-620,2");
    CHECK(get("creation.fire.left") == "fl21");
    CHECK(get("creation.arrow.left") == "arrowl19");
    CHECK(get("creation.arrow.right.at") == "138,194");
    CHECK(get("creation.pressed.ok") == "1");
    CHECK(get("creation.pressed.raise").empty());
    CHECK(get("creation.0.classIcon") == "ic_palad");
    CHECK(get("creation.0.class") == "Paladin");
    CHECK(get("creation.0.name") == "Ann");
    CHECK(get("creation.0.stat.might") == "13");
    CHECK(get("creation.0.stat.might.state") == "below");
    CHECK(get("creation.0.stat.luck.state").empty());
    CHECK(get("creation.1.stat.might.state") == "above");
    CHECK(get("creation.0.skill.0") == "Sword");
    CHECK(get("creation.0.skill.1") == "Spirit Magic");
    CHECK(get("creation.0.skill.2") == "None");
    CHECK(get("creation.0.skill.2.state") == "none");
    CHECK(get("creation.class.3.state") == "selected");
    CHECK(get("creation.class.0") == "Knight");
    CHECK(get("creation.offered.0") == "Dagger");
    CHECK(get("creation.offered.0.state").empty());
    CHECK(get("creation.pool") == "51");
    CHECK(get("creation.ready").empty());
}
