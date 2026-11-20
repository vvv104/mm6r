// Corpus test: every text table in icons.lod parses. Needs MM6R_DATA_PATH;
// skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/tab_table.h"

#include <doctest/doctest.h>

#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::TabTable;

TEST_CASE("data: every text table in icons.lod parses" * doctest::skip(!mm6r::test::hasData())) {
    const auto archive = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(archive.ok());

    int tables = 0;
    for (const auto& entry : archive.value().entries()) {
        std::string lower = entry.name;
        for (char& c : lower) {
            c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
        if (!lower.ends_with(".txt")) {
            continue;
        }
        CAPTURE(entry.name);
        const auto bytes = mm6r::data::unpackDataFile(archive.value().data(entry), entry.name);
        REQUIRE(bytes.ok());
        const std::string_view text(reinterpret_cast<const char*>(bytes.value().data()),
                                    bytes.value().size());

        const auto table = TabTable::parse(text, entry.name);
        if (!table) {
            FAIL(table.error().message, " ", table.error().context);
        }
        CHECK(table.value().rowCount() > 0);
        // Record ends are consumed: no cell keeps a carriage return.
        for (std::size_t r = 0; r < table.value().rowCount(); ++r) {
            for (const std::string& cell : table.value().row(r)) {
                CHECK(cell.find('\r') == std::string::npos);
            }
        }
        ++tables;
    }
    CHECK(tables == 30);
}
