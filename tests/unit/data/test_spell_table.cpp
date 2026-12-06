#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/spell_table.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::SpellTable;
using mm6r::data::TabTable;

TEST_CASE("SpellTable reads the spells of Spells.txt") {
    const auto table = TabTable::parse(
        "\t\r\n#\tFire Spells\t\tRes\tShort Name\tA\tX\tM\tSpell Description\tNormal\r\n"
        "1\t1\tTorch Light\tnone\tTorch Light\t1\t1\t1\tLight.\tDuration\tBrighter\tBrightest\r\n"
        "\tAir Spells\t\tRes\r\n"
        "13\t2\tStatic Charge\tElec\tStatic Chrg\t2\t1\t0\tShock.\ta\tb\tc\r\n",
        "Spells.txt");
    REQUIRE(table.ok());
    const auto spells = SpellTable::parse(table.value());
    REQUIRE(spells.spells().size() == 2);
    const auto* charge = spells.find(13);
    REQUIRE(charge != nullptr);
    CHECK(charge->inSchool == 2);
    CHECK(charge->name == "Static Charge");
    CHECK(charge->resistance == "Elec");
    CHECK(charge->shortName == "Static Chrg");
    CHECK(charge->cost == std::array<int, 3>{2, 1, 0});
    CHECK(charge->description == "Shock.");
    CHECK(charge->byMastery[2] == "c");
    CHECK(spells.find(2) == nullptr);
}

TEST_CASE("data: Spells.txt has 99 spells, 11 a school" * doctest::skip(!mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto bytes = mm6r::data::unpackDataFile(icons.value().data("spells.txt").value(), "spells.txt");
    REQUIRE(bytes.ok());
    const auto table = TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        "spells.txt");
    REQUIRE(table.ok());
    const auto spells = SpellTable::parse(table.value());
    REQUIRE(spells.spells().size() == 99);
    for (const auto& spell : spells.spells()) {
        CAPTURE(spell.number);
        CHECK(spell.inSchool == ((spell.number - 1) % 11) + 1);
        CHECK_FALSE(spell.name.empty());
        // Its texts' quotes as the game shows them: none doubled.
        CHECK(spell.description.find(R"("")") == std::string::npos);
        for (const auto& what : spell.byMastery) {
            CHECK(what.find(R"("")") == std::string::npos);
        }
    }
    CHECK(spells.find(1)->name == "Torch Light");
    CHECK(spells.find(99)->name == "Dark Containment");
}
