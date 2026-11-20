// Corpus test: every LOD archive of the player's installation opens and every
// entry lies inside it. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("data: every LOD archive opens" * doctest::skip(!mm6r::test::hasData())) {
    const std::filesystem::path dataDir = *mm6r::test::dataPath() / "data";
    REQUIRE(std::filesystem::is_directory(dataDir));

    int archives = 0;
    for (const auto& file : std::filesystem::directory_iterator(dataDir)) {
        std::string extension = file.path().extension().string();
        for (char& c : extension) {
            c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
        if (extension != ".lod") {
            continue;
        }
        CAPTURE(file.path().filename().string());
        const auto archive = LodArchive::open(file.path());
        if (!archive) {
            FAIL(archive.error().message, " ", archive.error().context);
        }
        CHECK_FALSE(archive.value().entries().empty());
        for (const auto& entry : archive.value().entries()) {
            CHECK_FALSE(entry.name.empty());
            CHECK(archive.value().data(entry).size() == entry.size);
        }
        ++archives;
    }
    CHECK(archives > 0);
}
