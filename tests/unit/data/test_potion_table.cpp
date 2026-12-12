#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/potion_table.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::PotionTable;
using mm6r::data::TabTable;

TEST_CASE("PotionTable reads what mixing makes, the mishaps and what does not mix") {
    const auto table = TabTable::parse("NOTES\t\t\tE1\tHurt\r\n"
                                       "\tpicture\tname\t21\t22\t23\r\n"
                                       "21\ta\tWeed\tno\t31\tE2\r\n"
                                       "22\tb\tJar\t31\tno\tE5\r\n",
                                       "USEITEMS.TXT");
    REQUIRE(table.ok());
    const auto potions = PotionTable::parse(table.value());
    CHECK(potions.size() == 3);
    REQUIRE(potions.mix(21, 22));
    CHECK(potions.mix(21, 22)->item == 31);
    CHECK(potions.mix(21, 22)->mishap == 0);
    REQUIRE(potions.mix(21, 23));
    CHECK(potions.mix(21, 23)->item == 0);
    CHECK(potions.mix(21, 23)->mishap == 2);
    CHECK_FALSE(potions.mix(21, 21));
    CHECK_FALSE(potions.mix(22, 23));
    CHECK_FALSE(potions.mix(40, 21));
}

TEST_CASE("data: every mix of the original goes both ways and makes a potion that is there" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto archive = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(archive.ok());
    const auto bytes =
        mm6r::data::unpackDataFile(archive.value().data("useitems.txt").value(), "useitems.txt");
    REQUIRE(bytes.ok());
    const auto table = TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        "useitems.txt");
    REQUIRE(table.ok());
    const auto potions = PotionTable::parse(table.value());
    int made = 0;
    for (int held = 160; held <= 188; ++held) {
        for (int target = 160; target <= 188; ++target) {
            const auto mix = potions.mix(held, target);
            const auto back = potions.mix(target, held);
            REQUIRE(mix.has_value() == back.has_value());
            if (mix) {
                CHECK(mix->item == back->item);
                CHECK(mix->mishap == back->mishap);
                CHECK((mix->mishap != 0 || (mix->item >= 164 && mix->item <= 188)));
                made += mix->mishap == 0 ? 1 : 0;
            }
        }
    }
    CHECK(made == 2 * (3 + 3 + 8 + 11));
}
