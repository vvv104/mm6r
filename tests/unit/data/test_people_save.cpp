#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/npc_table.h"
#include "mm6r/data/people_save.h"
#include "mm6r/data/tab_table.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <vector>

#include "support/data_path.h"

using mm6r::data::parsePeopleSave;
using mm6r::data::SavedPerson;
using mm6r::data::writePeopleSave;

TEST_CASE("writePeopleSave writes what parsePeopleSave reads and keeps what it does not know") {
    std::vector<std::byte> base(mm6r::data::kPeopleSaveSize);
    constexpr std::size_t kTwelve = 12 * 0x3C;
    base[kTwelve] = std::byte{0x77};        // the pointer to the name
    base[kTwelve + 0x08] = std::byte{0x80}; // with the party
    base[kTwelve + 0x14] = std::byte{9};
    base[kTwelve + 0x28] = std::byte{5}; // the second topic
    base[kTwelve + 0x30] = std::byte{3}; // not known
    base[kTwelve + 0x38] = std::byte{27};
    auto people = parsePeopleSave(base, "npcdata.bin");
    REQUIRE(people.ok());
    REQUIRE(people.value().size() == 400);
    auto& person = people.value()[12];
    CHECK(person.flags == SavedPerson::kWithParty);
    CHECK(person.house == 9);
    CHECK(person.topics[1] == 5);
    CHECK(person.newsItem == 27);
    CHECK(writePeopleSave(people.value(), base, "npcdata.bin").value() == base);

    person.house = 0xFFFFFFFF;
    person.reputation = -300;
    const auto written = writePeopleSave(people.value(), base, "npcdata.bin");
    REQUIRE(written.ok());
    CHECK(written.value()[kTwelve] == std::byte{0x77});
    CHECK(written.value()[kTwelve + 0x30] == std::byte{3});
    CHECK(parsePeopleSave(written.value(), "npcdata.bin").value()[12] == person);

    base.pop_back();
    CHECK_FALSE(parsePeopleSave(base, "npcdata.bin").ok());
    CHECK_FALSE(writePeopleSave(people.value(), base, "npcdata.bin").ok());
}

TEST_CASE(
    "saves: the people of the original's saves are read and written back, a new game's are the table's" *
    doctest::skip(!mm6r::test::hasSaves() || !mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto text =
        mm6r::data::unpackDataFile(icons.value().data("npcdata.txt").value(), "npcdata.txt").value();
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), "npcdata.txt");
    REQUIRE(table.ok());
    const auto fresh = mm6r::data::newPeople(mm6r::data::NpcTable::parse(table.value()));
    std::size_t fewest = mm6r::data::kSavedPeople;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto name = file.path().filename().string();
        CAPTURE(name);
        const auto save = mm6r::data::LodArchive::open(file.path());
        REQUIRE(save.ok());
        const auto bytes = save.value().data("npcdata.bin");
        REQUIRE(bytes.ok());
        const auto people = parsePeopleSave(bytes.value(), name);
        REQUIRE(people.ok());
        const bool same = writePeopleSave(people.value(), bytes.value(), name).value() ==
                          std::vector<std::byte>(bytes.value().begin(), bytes.value().end());
        CHECK(same);
        std::size_t changed = 0;
        for (std::size_t i = 0; i < fresh.size(); ++i) {
            changed += fresh[i] == people.value()[i] ? 0U : 1U;
        }
        fewest = std::min(fewest, changed);
    }
    CHECK(fewest == 0);
}
