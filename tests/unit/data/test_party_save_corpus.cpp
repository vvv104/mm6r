// Corpus test: the party.bin of every save of the original in
// MM6R_SAVES_PATH parses into four characters that hold together. Skipped
// when the variable is not set.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/party_save.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::SavedCharacter;

TEST_CASE("saves: every party.bin of the original's saves parses" * doctest::skip(!mm6r::test::hasSaves())) {
    int saves = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto name = file.path().filename().string();
        CAPTURE(name);
        const auto save = LodArchive::open(file.path());
        REQUIRE(save.ok());
        const auto bytes = save.value().data("party.bin");
        REQUIRE(bytes.ok());
        const auto party = mm6r::data::parsePartySave(bytes.value(), name);
        REQUIRE(party.ok());
        CHECK(party.value().gold >= 0);
        CHECK(party.value().food >= 0);
        for (const auto& character : party.value().characters) {
            CAPTURE(character.name);
            CHECK_FALSE(character.name.empty());
            CHECK(character.classIndex < 18);
            CHECK(character.levelBase >= 1);
            CHECK(character.birthYear > 1100);
            CHECK(character.birthYear < 1165);
            // Every equipped item and every cell where an item starts names an item.
            for (const auto slot : character.equipment) {
                if (slot != 0) {
                    REQUIRE(slot > 0);
                    REQUIRE(static_cast<std::size_t>(slot) <= SavedCharacter::kItems);
                    CHECK(character.items[static_cast<std::size_t>(slot) - 1].number > 0);
                }
            }
            for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
                const auto value = character.inventory[cell];
                if (value > 0) {
                    REQUIRE(static_cast<std::size_t>(value) <= SavedCharacter::kItems);
                    CHECK(character.items[static_cast<std::size_t>(value) - 1].number > 0);
                } else if (value < 0) {
                    // A cell covered by an item that starts in an earlier cell.
                    const auto start = static_cast<std::size_t>(-value - 1);
                    REQUIRE(start < cell);
                    CHECK(character.inventory[start] > 0);
                }
            }
        }
        ++saves;
    }
    CHECK(saves > 0);
}
