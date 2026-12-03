// Corpus test: MONSTERS.TXT of icons.lod has a kind for every monster of
// dmonlist.bin, numbered as it is. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/monster_table.h"
#include "mm6r/data/object_lists.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <ostream>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::TabTable;

TEST_CASE("data: MONSTERS.TXT has a kind for every monster of dmonlist.bin" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto bytes = mm6r::data::unpackDataFile(icons.value().data("monsters.txt").value(), "monsters.txt");
    REQUIRE(bytes.ok());
    const auto table = TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        "monsters.txt");
    REQUIRE(table.ok());
    const auto kinds = mm6r::data::MonsterTable::parse(table.value());

    const auto dmonlist =
        mm6r::data::unpackDataFile(icons.value().data("dmonlist.bin").value(), "dmonlist.bin");
    REQUIRE(dmonlist.ok());
    const auto list = mm6r::data::MonsterList::parse(dmonlist.value());
    REQUIRE(list.ok());

    REQUIRE(kinds.kinds().size() == list.value().entries().size());
    for (std::size_t i = 0; i < kinds.kinds().size(); ++i) {
        const auto& kind = kinds.kinds()[i];
        CAPTURE(kind.name);
        CHECK(kind.number == static_cast<int>(i) + 1);
        CHECK(kind.hitPoints > 0);
        CHECK(kind.level > 0);
        CHECK(kind.attack.damage.sides > 0);
        CHECK(kind.bonusTimes > 0);
    }
}
