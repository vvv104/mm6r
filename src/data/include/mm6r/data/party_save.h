#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// A base value and the bonus on top of it (statistics, resistances).
struct BaseBonus {
    std::int16_t base = 0;
    std::int16_t bonus = 0;
};

// An item a character carries (28 bytes, as in the chests of map states).
struct SavedItem {
    std::int32_t number = 0; // in ITEMS.TXT; 0 an empty slot
    std::int32_t bonus = 0;  // the standard bonus (STDITEMS.TXT) and its strength
    std::int32_t bonusStrength = 0;
    std::int32_t special = 0; // the special bonus (SPCITEMS.TXT)
    std::int32_t charges = 0;
    std::uint32_t flags = 0; // bit 0: identified
    std::uint8_t bodyLocation = 0;
    std::uint8_t maxCharges = 0;
    std::array<std::uint8_t, 2> unknown{};
};

// The statistics of a save in their order there; Speed comes before
// Accuracy, unlike the tables of the exe.
enum class SavedStatistic : std::uint8_t { Might, Intellect, Personality, Endurance, Speed, Accuracy, Luck };

// A spell on a character or on the party (read from the exe: 16 bytes, an
// i64 game time it ends at, u16 power, u16 mastery, u16 its picture on the
// screen, u8 the caster + 1, u8 flags).
struct SavedBuff {
    std::int64_t expires = 0; // GameClock ticks; 0 none
    std::uint16_t power = 0;
    std::uint16_t mastery = 0;
    std::uint16_t picture = 0; // the original's on the screen; not ours
    std::uint8_t caster = 0;   // + 1; 0 none
    std::uint8_t flags = 0;    // 1: given by a hireling, nothing spent on it
};
inline constexpr std::size_t kSavedBuffs = 16;

// A Lloyd's Beacon a character has set (read from the exe: 28 bytes).
struct SavedBeacon {
    std::int64_t expires = 0; // GameClock ticks; 0 none
    std::array<std::int32_t, 3> position{};
    std::int16_t yaw = 0; // as SavedParty's
    std::int16_t pitch = 0;
    std::int16_t unknown = 0;
    std::int16_t map = 0; // its place among the maps of games.lod, from 0
};

// One character of party.bin (5660 bytes, 03-data-formats.md).
struct SavedCharacter {
    static constexpr std::size_t kSize = 0x161C;
    static constexpr std::size_t kSkills = 31;
    static constexpr std::size_t kSpells = 100;
    static constexpr std::size_t kAwardBytes = 64;
    static constexpr std::size_t kItems = 138;
    // The skills of the schools of magic, in the order of the schools.
    static constexpr std::size_t kFirstSchoolSkill = 12;
    static constexpr std::size_t kSchools = 9;
    static constexpr std::size_t kInventoryCells = 126; // 14 × 9
    static constexpr std::size_t kConditions = 17;
    static constexpr std::size_t kEquipmentSlots = 16;
    static constexpr std::size_t kBeacons = 5;
    static constexpr std::size_t kEventBytes = 64;

    std::uint8_t face = 0;
    std::string name;
    std::uint8_t sex = 0;
    std::uint8_t classIndex = 0;           // the row of Class.txt, from 0 (Knight)
    std::array<BaseBonus, 7> statistics{}; // by SavedStatistic
    std::int16_t armorClassBonus = 0;
    std::int16_t levelBase = 0;
    std::int16_t levelBonus = 0;
    std::int16_t ageBonus = 0;
    // By the rows of SKILLDES.TXT: the level in the low 6 bits, 0x40 Expert,
    // 0x80 Master (measured in the original).
    std::array<std::uint8_t, kSkills> skills{};
    // The seven essences (Might ... Luck, by their numbers in ITEMS.TXT)
    // already drunk (read from the exe: an i32 each at +0x128).
    std::array<bool, 7> essences{};
    std::array<std::uint8_t, kSpells> spells{}; // 1: knows spell n + 1 (Spells.txt)
    // The awards (Awards.txt): award n is the bit 0x80 >> (n mod 8) of byte
    // n / 8 (measured on awards 56, 64 and 71).
    std::array<std::uint8_t, kAwardBytes> awards{};
    [[nodiscard]] bool hasAward(std::size_t award) const noexcept {
        return award / 8 < awards.size() && (awards[award / 8] & (0x80U >> (award % 8))) != 0;
    }
    std::vector<SavedItem> items; // items[i] is the item i + 1 that cells and slots name
    // Per cell of the bag, by rows: i + 1 for the cell where item i + 1
    // starts, -(1 + that cell) for the other cells it covers, 0 empty.
    std::array<std::int32_t, kInventoryCells> inventory{};
    std::array<BaseBonus, 5> resistances{};             // fire, cold, electricity, poison, magic
    std::array<SavedBuff, kSavedBuffs> buffs{};         // the spells on it (read from the exe: +0x1268)
    std::array<std::int64_t, kConditions> conditions{}; // when each began; 0 none
    std::int32_t skillPoints = 0;
    std::int32_t hitPoints = 0;
    std::int32_t spellPoints = 0;
    std::int32_t birthYear = 0;
    std::int64_t experience = 0;
    std::array<std::int32_t, kEquipmentSlots> equipment{}; // the item number in `items` + 1, 0 none
    std::uint8_t spellbookSchool = 0; // the school the spellbook is open at (read from the exe)
    std::uint8_t quickSpell = 0;
    std::uint16_t recovery = 0; // ticks before it can act again (read from the exe: +0x137C)
    // The bits events keep of the character (read from the exe: +0x1530, bit
    // n as award n stands in `awards`).
    std::array<std::uint8_t, kEventBytes> eventBits{};
    std::array<SavedBeacon, kBeacons> beacons{}; // read from the exe: +0x158C
    // How many times it cast these today (read from the exe: +0x1618, +0x1619).
    std::uint8_t divineInterventions = 0;
    std::uint8_t armageddons = 0;
    std::vector<std::byte> record; // all 5660 bytes, for what is not read

    [[nodiscard]] int skillLevel(std::size_t skill) const noexcept { return skills.at(skill) & 0x3F; }
    // 0 none, 1 Basic (Normal), 2 Expert, 3 Master.
    [[nodiscard]] int skillMastery(std::size_t skill) const noexcept;
};

// One of the two hirelings of party.bin (read from the exe: a record of
// NPCdata.txt's columns, 0x3C bytes at 0x5B34 and 0x5B70; its name pointer
// at +0 is set while the place is taken, the name kept apart at 0xFBFE and
// 0xFC62, 100 bytes each).
struct SavedHireling {
    std::string name;
    std::uint32_t picture = 0;    // +4
    std::uint32_t flags = 0;      // +8: 0x80 with the party
    std::uint32_t profession = 0; // +0x18
    bool acted = false;           // +0x34: did today what it does once a day
};

// party.bin of a save (64 720 bytes in MM6).
struct SavedParty {
    // Where the party stands (x, y, z of its feet), the way it faces (2048 a
    // turn, 0 east) and the game's time (GameClock ticks): measured in the
    // original, at 0x28, 0x34 and 0x98.
    std::array<std::int32_t, 3> position{};
    std::int32_t yaw = 0;
    std::int32_t pitch = 0; // at 0x38 (read from the exe)
    std::uint64_t ticks = 0;
    // What `ticks` is by the calendar (read from the exe: seven i32 at 0xA0,
    // kept beside it; the month, the week and the day from 0).
    struct Date {
        std::int32_t year = 0;
        std::int32_t month = 0;
        std::int32_t week = 0; // of the month
        std::int32_t day = 0;  // of the month
        std::int32_t hour = 0;
        std::int32_t minute = 0;
        std::int32_t second = 0;

        friend bool operator==(const Date&, const Date&) = default;
    };
    Date date{};
    std::int32_t food = 0;
    std::int32_t gold = 0;
    std::int32_t bankGold = 0;
    // The party's reputation, as the exe weighs it with its hirelings (read
    // from the exe: Master of Light from 1000, of Dark to -1000).
    std::int32_t reputation = 0;
    // The bribes paid to the people of the street (read from the exe: 0xDC).
    std::int32_t bribes = 0;
    // From when the shrines may be prayed at again (read from the exe:
    // 0x5C1C, GameClock ticks); 0 at first.
    std::int64_t pilgrimage = 0;
    // The bounties of the three town halls (read from the exe: from when a
    // new one at 0x5BD4, the kinds of monsters at 0x155, whether killed at
    // 0x158), and how many were collected (0xF4).
    struct Bounty {
        std::int64_t until = 0;
        std::uint8_t kind = 0;
        bool killed = false;
    };
    std::array<Bounty, 3> bounties{};
    std::int32_t bountiesCollected = 0;
    // How many times the party died (read from the exe: an i32 at 0xE8, the
    // number in the text of its award).
    std::int32_t deaths = 0;
    std::int32_t prisonTerms = 0; // +0xF0
    // The fights won in the Arena, of each level (read from the exe: bytes at 0x14E).
    std::array<std::uint8_t, 4> arenaWins{};
    // In the air by Fly (read from the exe: an i32 at 0x78).
    bool flying = false;
    // How many people of NPCdata.txt are with the party besides its
    // hirelings (read from the exe: a byte at 0x96; it counts them anew only
    // as they come and go, and shows as many).
    std::uint8_t followers = 0;
    // The item in the hand, on the pointer (read from the exe: 0x5BAC).
    SavedItem hand{};
    // Till when the hit and spell points worn items and spells give and take
    // by the time passed are counted (read from the exe: GameClock ticks at
    // 0x5BCC): the original counts them at once for all the time since.
    std::uint64_t wearCountedTo = 0;
    // The town Town Portal takes the party to below Master, a MapStats row
    // (read from the exe: a byte at 0x8B).
    std::int32_t lastTown = 0;
    // The days since the party last rested and healed (read from the exe: a
    // byte at 0xFC, the quest bits right behind it).
    std::int32_t daysWithoutRest = 0;
    // The artifacts found, one byte each (read from the exe: 30 at 0x15B).
    std::array<std::uint8_t, 30> artifactsFound{};
    // Of each tavern, whether the party drank there (bits, the high bit of a
    // byte first) and the tip it was told there (its news item; 0 none):
    // read from the exe, 3 bytes at 0x180 and 21 at 0x183.
    std::array<std::uint8_t, 3> tavernDrinks{};
    std::array<std::uint8_t, 21> tavernTips{};
    // The quest bits (Quests.txt) and auto notes (Autonote.txt) set, by
    // number, ascending (measured in the original, M7: 64 bytes of quest bits
    // at 0xFD, bit n of quest n; 16 bytes of notes at 0x13D, bit n - 1 of
    // note n; the high bit of a byte first).
    std::vector<std::int32_t> questBits;
    std::vector<std::int32_t> autonotes;
    std::array<SavedBuff, kSavedBuffs> buffs{}; // the spells on the party (read from the exe: 0x1C4)
    std::array<SavedCharacter, 4> characters;
    std::array<std::optional<SavedHireling>, 2> hirelings{};
    // When each of the six counters of days of events began (GameClock
    // ticks; 0 not counting): read from the exe, 0x5BEC.
    std::array<std::int64_t, 6> dayCounters{};
    // What the shops have, by place (placeOfHouse), kShelf places each (an
    // item of number 0: an empty one), and when each makes its goods anew
    // (GameClock ticks; 0 none made yet). Read from the exe: the usual goods
    // of the houses below kShops at 0x5E6C; at 0x9C1C their Special ones and,
    // from kShops on, the books of the guilds; the times at 0x5C24.
    static constexpr std::size_t kShelf = 12;
    static constexpr std::size_t kShops = 47;
    static constexpr std::size_t kTradingHouses = 73;
    std::vector<SavedItem> usualGoods = std::vector<SavedItem>(kShops * kShelf);
    std::vector<SavedItem> specialGoods = std::vector<SavedItem>(kTradingHouses * kShelf);
    std::array<std::int64_t, kTradingHouses> restockAt{};
    // The place of the goods of house `house` (2DEvents.txt): a shop's its
    // number, below kShops; a guild's (119 on) its number less
    // kGuildShift (found in the exe: 0x4a46a5, 0x4a46d1); nullopt for none.
    static constexpr std::uint32_t kGuildShift = 72;
    [[nodiscard]] static std::optional<std::size_t> placeOfHouse(std::uint32_t house) noexcept;
    // The house of the goods at `place`, the other way round.
    [[nodiscard]] static std::uint32_t houseOfPlace(std::size_t place) noexcept;
};

// header.bin of a save: the name the player gave it and the file of the
// map the party is on (measured in the original: 20 bytes each, at 0 and 20),
// and the time of the game (i64 at 40).
struct SaveHeader {
    std::string name;
    std::string map; // as MapStats.txt names it (oute3.odm)
    std::uint64_t ticks = 0;
};
[[nodiscard]] core::Result<SaveHeader> parseSaveHeader(std::span<const std::byte> bytes,
                                                       const std::string& source);

// `header` as header.bin, 100 bytes; fails on a name or a map of 20
// characters and more.
[[nodiscard]] core::Result<std::vector<std::byte>> writeSaveHeader(const SaveHeader& header,
                                                                   const std::string& source);

// Reads party.bin. `source` names it in errors.
[[nodiscard]] core::Result<SavedParty> parsePartySave(std::span<const std::byte> bytes,
                                                      const std::string& source);

// `party` as party.bin, over `base`: a party.bin whose bytes that no field
// above reads are kept. Where the party stands is written to both its places
// (read from the exe: 0x28 and, as it was in the frame last drawn, which the
// original saves it from, 0x3C). The pointers to the hirelings' names are only set or
// not: the original puts its own there as it loads. Fails on a base of
// another size than the original's and on what its fields cannot hold.
inline constexpr std::size_t kPartySaveSize = 64720;
[[nodiscard]] core::Result<std::vector<std::byte>>
writePartySave(const SavedParty& party, std::span<const std::byte> base, const std::string& source);

// The base of a party that came from no save: zeros but for what a new game
// of the original puts where no field above reads (the same in every save
// seen: the numbers of the party's body and moves, its characters' faces at
// rest).
[[nodiscard]] std::vector<std::byte> newPartySave();
// clock.bin and overlay.bin of a game that came from no save: the pace of the
// original's timer, which counts anew as it loads, and no pictures over the
// screen (seen in its saves).
[[nodiscard]] std::vector<std::byte> newClockSave();
[[nodiscard]] std::vector<std::byte> newOverlaySave();

} // namespace mm6r::data
