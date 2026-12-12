#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/ui/spell_text.h"

#include <doctest/doctest.h>

#include <array>
#include <format>
#include <ostream>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::ui::Strings;
using mm6r::ui::withOwnTexts;

TEST_CASE("withOwnTexts gives a spell the texts of our own, whole or a part, and leaves the rest") {
    const auto strings = Strings::parse(
        R"({"spells": {"7": {"description": "New.", "expert": {"from": "1 day", "to": "3 days"},
                             "master": {"from": "no such part", "to": "x"}},
                       "8": {"normal": {"from": " here", "to": ""}}}})",
        "test");
    REQUIRE(strings.ok());
    mm6r::data::Spell spell;
    spell.number = 7;
    spell.name = "A name";
    spell.description = "Old.";
    spell.byMastery = {"Works here", "Less than 1 day a point", "Best"};
    const auto seventh = withOwnTexts(spell, strings.value());
    CHECK(seventh.name == "A name");
    CHECK(seventh.description == "New.");
    CHECK(seventh.byMastery == std::array<std::string, 3>{"Works here", "Less than 3 days a point", "Best"});
    spell.number = 8;
    const auto eighth = withOwnTexts(spell, strings.value());
    CHECK(eighth.description == "Old.");
    CHECK(eighth.byMastery[0] == "Works");
    spell.number = 9;
    CHECK(withOwnTexts(spell, strings.value()).byMastery == spell.byMastery);
}

TEST_CASE("withOwnTexts makes the quotes straight and drops the spaces too many") {
    const auto none = Strings::parse("{}", "test");
    REQUIRE(none.ok());
    mm6r::data::Spell spell;
    spell.number = 1;
    spell.description = " The \x93point\x94 of a  monster\x92s end.   Then  . ";
    CHECK(withOwnTexts(spell, none.value()).description == "The \"point\" of a monster's end.  Then.");
}

TEST_CASE("data: every text of lang/en.json changes its spell of Spells.txt" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto strings = Strings::load(MM6R_LANG_DIR "/en.json");
    REQUIRE(strings.ok());
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto bytes = mm6r::data::unpackDataFile(icons.value().data("spells.txt").value(), "spells.txt");
    REQUIRE(bytes.ok());
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        "spells.txt");
    REQUIRE(table.ok());
    const auto spells = mm6r::data::SpellTable::parse(table.value());
    const auto none = Strings::parse("{}", "test");
    REQUIRE(none.ok());
    int changed = 0;
    for (const auto& spell : spells.spells()) {
        CAPTURE(spell.number);
        const auto own = withOwnTexts(spell, strings.value());
        const auto theirs = withOwnTexts(spell, none.value());
        const std::array<std::string_view, 4> fields{"description", "normal", "expert", "master"};
        const std::array before{theirs.description, theirs.byMastery[0], theirs.byMastery[1],
                                theirs.byMastery[2]};
        const std::array after{own.description, own.byMastery[0], own.byMastery[1], own.byMastery[2]};
        for (std::size_t i = 0; i < fields.size(); ++i) {
            const auto key = std::format("spells.{}.{}", spell.number, fields.at(i));
            const bool given = strings.value().has(key) || strings.value().has(key + ".from");
            CHECK((before.at(i) != after.at(i)) == given);
            changed += given ? 1 : 0;
        }
    }
    CHECK(changed == 47);
}
