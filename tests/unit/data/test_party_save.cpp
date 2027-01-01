#include "mm6r/data/party_save.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

using mm6r::data::parsePartySave;
using mm6r::data::SavedCharacter;
using mm6r::data::SavedStatistic;

namespace {

constexpr std::size_t kPartySize = 64720;
constexpr std::size_t kFirst = 0x2C4;

template <typename T>
void put(std::vector<std::byte>& bytes, std::size_t offset, T value) {
    std::memcpy(bytes.data() + offset, &value, sizeof(T));
}

void putText(std::vector<std::byte>& bytes, std::size_t offset, const std::string& text) {
    std::memcpy(bytes.data() + offset, text.data(), text.size());
}

std::size_t character(std::size_t i) {
    return kFirst + (i * SavedCharacter::kSize);
}

TEST_CASE("SavedParty: a shop's goods at its number, a guild's 72 lower, as the exe") {
    using mm6r::data::SavedParty;
    CHECK(SavedParty::placeOfHouse(15) == 15u);
    CHECK(SavedParty::placeOfHouse(46) == 46u);
    CHECK_FALSE(SavedParty::placeOfHouse(47).has_value());
    CHECK_FALSE(SavedParty::placeOfHouse(118).has_value());
    CHECK(SavedParty::placeOfHouse(119) == 47u); // the first guild
    CHECK(SavedParty::placeOfHouse(140) == 68u);
    CHECK(SavedParty::placeOfHouse(144) == 72u);
    CHECK_FALSE(SavedParty::placeOfHouse(145).has_value());
    for (std::size_t place = 0; place < SavedParty::kTradingHouses; ++place) {
        CHECK(SavedParty::placeOfHouse(SavedParty::houseOfPlace(place)) == place);
    }
}

} // namespace

TEST_CASE("parsePartySave reads the party and its characters") {
    std::vector<std::byte> bytes(kPartySize);
    put<std::int32_t>(bytes, 0xBC, 7);
    put<std::uint8_t>(bytes, 0x180, 0x80);    // drank in the first tavern
    put<std::uint8_t>(bytes, 0x183 + 20, 31); // the last tavern's tip
    put<std::int32_t>(bytes, 0xE0, 200);
    put<std::int32_t>(bytes, 0xE4, 1000);
    put<std::int32_t>(bytes, 0xD8, -400);
    put<std::int64_t>(bytes, 0x5C1C, 10321920);     // the next pilgrimage
    put<std::int64_t>(bytes, 0x5BD4 + 8, 20643840); // the second town hall's bounty
    put<std::uint8_t>(bytes, 0x155 + 1, 12);
    put<std::uint8_t>(bytes, 0x158 + 1, 1);
    put<std::int32_t>(bytes, 0xF4, 5);
    put<std::uint8_t>(bytes, 0x8B, 10); // the last town: Silver Cove
    bytes[0x15B + 2] = std::byte{1};
    put<std::uint8_t>(bytes, 0xFC, 2);         // days without rest, a byte
    put<std::uint8_t>(bytes, 0xFD, 0x40);      // quest 1
    put<std::uint8_t>(bytes, 0xFD + 10, 0x30); // quests 82 and 83
    put<std::uint8_t>(bytes, 0xFD + 63, 0x01); // quest 511
    put<std::uint8_t>(bytes, 0x13D + 0, 0x20); // note 3 (measured: its bit 2)
    put<std::uint8_t>(bytes, 0x13D + 6, 0x04); // note 54
    const auto c = character(2);
    put<std::uint8_t>(bytes, c, 5);
    putText(bytes, c + 1, "Serena");
    put<std::uint8_t>(bytes, c + 0x11, 1);
    put<std::uint8_t>(bytes, c + 0x12, 3);
    put<std::int16_t>(bytes, c + 0x14, 11);                    // Might
    put<std::int16_t>(bytes, c + 0x14 + 0x10, 13);             // Speed
    put<std::int16_t>(bytes, c + 0x14 + 0x14, 15);             // Accuracy
    put<std::int16_t>(bytes, c + 0x14 + 0x16, -2);             // its bonus
    put<std::int16_t>(bytes, c + 0x32, 4);                     // level
    put<std::uint8_t>(bytes, c + 0x60 + 25, 0x43);             // Meditation 3, Expert
    put<std::uint8_t>(bytes, c + 0x60 + 24, 0x81);             // Bodybuilding 1, Master
    put<std::uint8_t>(bytes, c + 0x60 + 6, 1);                 // Mace 1
    put<std::uint8_t>(bytes, c + 0xBF + 66, 1);                // spell 67
    put<std::uint8_t>(bytes, c + 0x7F + 8, 0x80);              // award 64 (measured order)
    put<std::int32_t>(bytes, c + 0x144 + 28, 84);              // item 2: number
    put<std::uint32_t>(bytes, c + 0x144 + 28 + 20, 1);         // its flags
    put<std::int32_t>(bytes, c + 0x105C + 0x7C, 2);            // cell 3 of row 2
    put<std::int16_t>(bytes, c + 0x1254 + 2, 5);               // fire bonus
    put<std::int64_t>(bytes, c + 0x1380 + 0x80, 123456789012); // condition 16
    put<std::int32_t>(bytes, c + 0x1410, 3);
    put<std::int32_t>(bytes, c + 0x128 + (2 * 4), 1); // the Essence of Personality drunk
    put<std::int32_t>(bytes, c + 0x1414, 24);
    put<std::int32_t>(bytes, c + 0x1418, 22);
    put<std::int32_t>(bytes, c + 0x141C, 1140);
    put<std::int64_t>(bytes, c + 0x1420, 5000000000);
    put<std::int32_t>(bytes, c + 0x1428 + 4, 2); // main hand: item 2
    put<std::uint8_t>(bytes, c + 0x152E, 6);
    put<std::uint8_t>(bytes, c + 0x152F, 9);

    const auto parsed = parsePartySave(bytes, "party.bin");
    REQUIRE(parsed.ok());
    const auto& party = parsed.value();
    CHECK(party.food == 7);
    CHECK(party.gold == 200);
    CHECK(party.daysWithoutRest == 2);
    CHECK(party.questBits == std::vector<std::int32_t>{1, 82, 83, 511});
    CHECK(party.autonotes == std::vector<std::int32_t>{3, 54});
    CHECK(party.bankGold == 1000);
    CHECK(party.reputation == -400);
    CHECK(party.pilgrimage == 10321920);
    CHECK(party.bounties.at(1).until == 20643840);
    CHECK(party.bounties.at(1).kind == 12);
    CHECK(party.bounties.at(1).killed);
    CHECK_FALSE(party.bounties.at(0).killed);
    CHECK(party.bountiesCollected == 5);
    CHECK(party.lastTown == 10);
    CHECK(party.artifactsFound[2] == 1);
    CHECK(party.artifactsFound[0] == 0);
    CHECK(party.tavernDrinks[0] == 0x80);
    CHECK(party.tavernTips[20] == 31);
    const auto& serena = party.characters[2];
    CHECK(serena.face == 5);
    CHECK(serena.name == "Serena");
    CHECK(serena.sex == 1);
    CHECK(serena.classIndex == 3);
    CHECK(serena.statistics[static_cast<std::size_t>(SavedStatistic::Might)].base == 11);
    CHECK(serena.statistics[static_cast<std::size_t>(SavedStatistic::Speed)].base == 13);
    CHECK(serena.statistics[static_cast<std::size_t>(SavedStatistic::Accuracy)].base == 15);
    CHECK(serena.statistics[static_cast<std::size_t>(SavedStatistic::Accuracy)].bonus == -2);
    CHECK(serena.levelBase == 4);
    CHECK(serena.skillLevel(25) == 3);
    CHECK(serena.skillMastery(25) == 2);
    CHECK(serena.skillLevel(24) == 1);
    CHECK(serena.skillMastery(24) == 3);
    CHECK(serena.skillMastery(6) == 1);
    CHECK(serena.skillMastery(0) == 0);
    CHECK(serena.spells[66] == 1);
    CHECK(serena.hasAward(64));
    CHECK_FALSE(serena.hasAward(71));
    CHECK_FALSE(serena.hasAward(63));
    REQUIRE(serena.items.size() == SavedCharacter::kItems);
    CHECK(serena.items[1].number == 84);
    CHECK(serena.items[1].flags == 1);
    CHECK(serena.items[0].number == 0);
    CHECK(serena.inventory[(14 * 2) + 3] == 2);
    CHECK(serena.inventory[3] == 0);
    CHECK(serena.resistances[0].bonus == 5);
    CHECK(serena.conditions[16] == 123456789012);
    CHECK(serena.skillPoints == 3);
    CHECK(serena.hitPoints == 24);
    CHECK(serena.spellPoints == 22);
    CHECK(serena.birthYear == 1140);
    CHECK(serena.experience == 5000000000);
    CHECK(serena.equipment[1] == 2);
    CHECK(serena.spellbookSchool == 6);
    CHECK(serena.quickSpell == 9);
    CHECK(serena.essences == std::array<bool, 7>{false, false, true, false, false, false, false});
    REQUIRE(serena.record.size() == SavedCharacter::kSize);
    CHECK(serena.record[1] == std::byte{'S'});
    CHECK(party.characters[0].name.empty());
}

TEST_CASE("parsePartySave reads the spells on the party and on each character") {
    std::vector<std::byte> bytes(kPartySize);
    // Protection from Cold (the party's second), Stone Skin (a character's fifth).
    put<std::int64_t>(bytes, 0x1C4 + 16, 123456789);
    put<std::uint16_t>(bytes, 0x1C4 + 16 + 8, 14);
    put<std::uint16_t>(bytes, 0x1C4 + 16 + 10, 2);
    put<std::uint8_t>(bytes, 0x1C4 + 16 + 14, 3);
    const auto c = character(1) + 0x1268 + (4 * 16);
    put<std::int64_t>(bytes, c, 987654321);
    put<std::uint16_t>(bytes, c + 8, 12);
    put<std::uint16_t>(bytes, c + 10, 3);
    put<std::uint8_t>(bytes, c + 14, 2);
    put<std::uint8_t>(bytes, c + 15, 1);
    const auto party = parsePartySave(bytes, "party.bin");
    REQUIRE(party);
    const auto& cold = party.value().buffs.at(1);
    CHECK(cold.expires == 123456789);
    CHECK(cold.power == 14);
    CHECK(cold.mastery == 2);
    CHECK(cold.caster == 3);
    CHECK(party.value().buffs.at(0).expires == 0);
    const auto& skin = party.value().characters.at(1).buffs.at(4);
    CHECK(skin.expires == 987654321);
    CHECK(skin.power == 12);
    CHECK(skin.mastery == 3);
    CHECK(skin.caster == 2);
    CHECK(skin.flags == 1);
    CHECK(party.value().characters.at(0).buffs.at(4).expires == 0);
}

TEST_CASE("parsePartySave reads the two hirelings, the places of the exe") {
    std::vector<std::byte> bytes(kPartySize);
    // The second place taken: its name pointer set, the name kept apart.
    put<std::uint32_t>(bytes, 0x5B70, 0x0091'88D2);
    put<std::uint32_t>(bytes, 0x5B70 + 4, 117);
    put<std::uint32_t>(bytes, 0x5B70 + 8, 0x80);
    put<std::uint32_t>(bytes, 0x5B70 + 0x18, 6);
    put<std::uint32_t>(bytes, 0x5B70 + 0x34, 1);
    putText(bytes, 0xFC62, "Erin the Tracker");
    putText(bytes, 0xFBFE, "left behind"); // the first place is empty, its old name stays
    const auto party = mm6r::data::parsePartySave(bytes, "party.bin");
    REQUIRE(party.ok());
    CHECK_FALSE(party.value().hirelings[0].has_value());
    REQUIRE(party.value().hirelings[1].has_value());
    const auto erin = party.value().hirelings[1].value_or(mm6r::data::SavedHireling{});
    CHECK(erin.name == "Erin the Tracker");
    CHECK(erin.picture == 117);
    CHECK(erin.flags == 0x80);
    CHECK(erin.profession == 6);
    CHECK(erin.acted);
}

TEST_CASE("parsePartySave reads where the party stands, the way it faces and the time") {
    std::vector<std::byte> bytes(kPartySize);
    put<std::int32_t>(bytes, 0x28, -9728);
    put<std::int32_t>(bytes, 0x2C, 17920);
    put<std::int32_t>(bytes, 0x30, 96);
    put<std::int32_t>(bytes, 0x34, 1536);
    put<std::uint64_t>(bytes, 0x98, 0x1'2345'6789ULL);
    const auto parsed = parsePartySave(bytes, "party.bin");
    REQUIRE(parsed.ok());
    CHECK(parsed.value().position == std::array<std::int32_t, 3>{-9728, 17920, 96});
    CHECK(parsed.value().yaw == 1536);
    CHECK(parsed.value().ticks == 0x1'2345'6789ULL);
}

TEST_CASE("parseSaveHeader reads the save's name and the map the party is on") {
    std::vector<std::byte> bytes(100);
    putText(bytes, 0, "AllSpells");
    putText(bytes, 20, "oute3.odm");
    const auto header = mm6r::data::parseSaveHeader(bytes, "header.bin");
    REQUIRE(header.ok());
    CHECK(header.value().name == "AllSpells");
    CHECK(header.value().map == "oute3.odm");

    const std::vector<std::byte> shorter(39);
    CHECK_FALSE(mm6r::data::parseSaveHeader(shorter, "header.bin").ok());
}

TEST_CASE("writeSaveHeader writes what parseSaveHeader reads") {
    const auto bytes =
        mm6r::data::writeSaveHeader({.name = "A name", .map = "d01.blv", .ticks = 0x1'2345'6789ULL}, "a");
    REQUIRE(bytes.ok());
    CHECK(bytes.value().size() == 100);
    const auto header = mm6r::data::parseSaveHeader(bytes.value(), "a");
    REQUIRE(header.ok());
    CHECK(header.value().name == "A name");
    CHECK(header.value().map == "d01.blv");
    CHECK(header.value().ticks == 0x1'2345'6789ULL);
    const std::string tooLong(20, 'n');
    CHECK_FALSE(mm6r::data::writeSaveHeader({.name = tooLong, .map = "d01.blv"}, "a").ok());
}

TEST_CASE("newPartySave is a party.bin nothing is said in") {
    const auto bytes = mm6r::data::newPartySave();
    REQUIRE(bytes.size() == mm6r::data::kPartySaveSize);
    const auto party = parsePartySave(bytes, "new");
    REQUIRE(party.ok());
    CHECK(party.value().gold == 0);
    CHECK(party.value().questBits.empty());
    CHECK(party.value().characters[0].name.empty());
    CHECK(mm6r::data::newClockSave().size() == 40);
    CHECK(mm6r::data::newOverlaySave().size() == 1008);
}

TEST_CASE("parsePartySave refuses a party.bin of another size than the original's") {
    constexpr std::size_t kCharactersEnd = kFirst + (4 * SavedCharacter::kSize);
    for (const std::size_t size : {std::size_t{0}, kCharactersEnd - 1, kCharactersEnd, kPartySize / 2,
                                   kPartySize - 1, kPartySize + 1}) {
        CAPTURE(size);
        const std::vector<std::byte> bytes(size);
        const auto parsed = parsePartySave(bytes, "party.bin");
        REQUIRE_FALSE(parsed.ok());
        CHECK(parsed.error().context == "party.bin");
    }
}

TEST_CASE("writePartySave keeps what it does not know and writes what changed") {
    std::vector<std::byte> base(mm6r::data::kPartySaveSize);
    put<std::uint32_t>(base, 0x5B34, 0x00ABCDEF); // the first hireling's name, a pointer
    putText(base, 0xFBFE, "Wilhelmina");
    put<std::int32_t>(base, character(0) + 0x128, 7); // the Essence of Might drunk
    base[0x5000] = std::byte{0x5A};                   // in a character, not read
    base[0xF000] = std::byte{0xA5};                   // behind them, not read
    put<std::int32_t>(base, 0x5C, -50);               // falling, as a new game begins
    auto parsed = parsePartySave(base, "party.bin");
    REQUIRE(parsed.ok());
    auto& party = parsed.value();
    REQUIRE(party.hirelings[0].has_value());

    party.gold = 321;
    party.position = {100, -200, 300};
    party.yaw = 512;
    party.daysWithoutRest = 1000; // more than a byte
    party.questBits = {1, 511};
    party.autonotes = {3};
    party.characters[1].name = "Serena";
    party.hirelings[1] = mm6r::data::SavedHireling{
        .name = "Tom", .picture = 12, .flags = 0x80, .profession = 4, .acted = true};
    const auto written = mm6r::data::writePartySave(party, base, "party.bin");
    REQUIRE(written.ok());
    const auto& bytes = written.value();
    CHECK(bytes[0x5000] == std::byte{0x5A});
    CHECK(bytes[0xF000] == std::byte{0xA5});
    CHECK(bytes[0x5B34] == std::byte{0xEF}); // the pointer as it was
    CHECK(bytes[character(0) + 0x128] == std::byte{7});
    // Where the party stands, and where the original saves it from.
    CHECK(bytes[0x28] == std::byte{100});
    CHECK(bytes[0x3C] == std::byte{100});
    // Standing: no speed up or down, or the original, loading it, shakes the
    // view till a jump (found in the exe: 0x908ccc, read at 0x463a23).
    CHECK(bytes[0x5C] == std::byte{0});
    CHECK(bytes[0x5F] == std::byte{0});
    CHECK(bytes[0xFC] == std::byte{0xFF});

    const auto again = parsePartySave(bytes, "party.bin");
    REQUIRE(again.ok());
    CHECK(again.value().gold == 321);
    CHECK(again.value().position == party.position);
    CHECK(again.value().questBits == party.questBits);
    CHECK(again.value().autonotes == party.autonotes);
    CHECK(again.value().characters[1].name == "Serena");
    REQUIRE(again.value().hirelings[1].has_value());
    CHECK(again.value().hirelings[1]->name == "Tom");
    CHECK(again.value().hirelings[1]->acted);

    party.hirelings[0].reset();
    const auto left = mm6r::data::writePartySave(party, base, "party.bin");
    REQUIRE(left.ok());
    CHECK_FALSE(parsePartySave(left.value(), "party.bin").value().hirelings[0].has_value());
}

TEST_CASE("writePartySave refuses what party.bin cannot hold") {
    const std::vector<std::byte> base(mm6r::data::kPartySaveSize);
    const auto party = parsePartySave(base, "party.bin");
    REQUIRE(party.ok());
    const auto fails = [&base](const mm6r::data::SavedParty& with) {
        return !mm6r::data::writePartySave(with, base, "party.bin").ok();
    };
    CHECK_FALSE(fails(party.value()));
    CHECK_FALSE(mm6r::data::writePartySave(party.value(), std::span(base).first(100), "party.bin").ok());
    auto quest = party.value();
    quest.questBits = {512};
    CHECK(fails(quest));
    auto note = party.value();
    note.autonotes = {0};
    CHECK(fails(note));
    auto named = party.value();
    named.characters[0].name = "a name of 16 chr";
    CHECK(fails(named));
    auto items = party.value();
    items.characters[0].items.pop_back();
    CHECK(fails(items));
}

TEST_CASE(
    "parsePartySave reads the counters, the shops and what a character keeps, writePartySave writes them") {
    std::vector<std::byte> base(mm6r::data::kPartySaveSize);
    put<std::int64_t>(base, 0x5BEC + 8, 12345);      // the second counter of days
    put<std::int64_t>(base, 0x5C24 + (8 * 15), 777); // house 15 renews its goods then
    put<std::int32_t>(base, 0x5E6C + (((15 * 12) + 1) * 28), 64);
    put<std::int32_t>(base, 0x9C1C + (((15 * 12) + 2) * 28), 65);
    put<std::int32_t>(base, 0x9C1C + (((72 * 12) + 11) * 28), 66); // the last guild's last place
    put<std::int32_t>(base, 0x78, 1);                              // in the air
    base[0x96] = std::byte{2};                                     // two with it
    put<std::int32_t>(base, 0xE8, 3);                              // died three times
    put<std::int32_t>(base, 0xF0, 2);                              // two prison terms
    base[0x14E + 2] = std::byte{6};                                // won as Knights in the Arena
    put<std::int32_t>(base, 0x5BAC, 94);                           // an item in the hand
    put<std::uint32_t>(base, 0x5BAC + 20, 1);
    put<std::int64_t>(base, 0x5BCC, 4321);
    const auto at = character(2);
    put<std::uint16_t>(base, at + 0x137C, 90);
    base[at + 0x1530 + 1] = std::byte{0x40}; // bit 9
    put<std::int64_t>(base, at + 0x158C + 28, 5000);
    put<std::int32_t>(base, at + 0x158C + 28 + 8, -100);
    put<std::int16_t>(base, at + 0x158C + 28 + 0x14, 512);
    put<std::int16_t>(base, at + 0x158C + 28 + 0x1A, 7);
    base[at + 0x1618] = std::byte{1};
    base[at + 0x1619] = std::byte{2};

    const auto parsed = parsePartySave(base, "party.bin");
    REQUIRE(parsed.ok());
    const auto& party = parsed.value();
    CHECK(party.flying);
    CHECK(party.followers == 2);
    CHECK(party.deaths == 3);
    CHECK(party.prisonTerms == 2);
    CHECK(party.arenaWins == std::array<std::uint8_t, 4>{0, 0, 6, 0});
    CHECK(party.hand.number == 94);
    CHECK(party.hand.flags == 1);
    CHECK(party.wearCountedTo == 4321);
    CHECK(party.dayCounters[1] == 12345);
    CHECK(party.restockAt[15] == 777);
    CHECK(party.usualGoods[(15 * 12) + 1].number == 64);
    CHECK(party.specialGoods[(15 * 12) + 2].number == 65);
    CHECK(party.specialGoods.back().number == 66);
    const auto& third = party.characters[2];
    CHECK(third.recovery == 90);
    CHECK(third.eventBits[1] == 0x40);
    CHECK(third.beacons[1].expires == 5000);
    CHECK(third.beacons[1].position[0] == -100);
    CHECK(third.beacons[1].yaw == 512);
    CHECK(third.beacons[1].map == 7);
    CHECK(third.divineInterventions == 1);
    CHECK(third.armageddons == 2);

    // Over an empty one all of it is written where it was.
    const std::vector<std::byte> empty(mm6r::data::kPartySaveSize);
    const auto written = mm6r::data::writePartySave(party, empty, "party.bin");
    REQUIRE(written.ok());
    CHECK(written.value() == base);

    auto fewer = party;
    fewer.usualGoods.pop_back();
    CHECK_FALSE(mm6r::data::writePartySave(fewer, empty, "party.bin").ok());
}
