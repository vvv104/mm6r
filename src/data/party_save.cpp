#include "mm6r/data/party_save.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <array>
#include <concepts>
#include <format>
#include <string_view>
#include <utility>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

// Offsets in party.bin and in a character's record (03-data-formats.md).
constexpr std::size_t kPosition = 0x28;
constexpr std::size_t kYaw = 0x34;
constexpr std::size_t kPitch = 0x38;
constexpr std::size_t kDrawnPosition = 0x3C; // x, y, z, yaw, pitch as at kPosition
constexpr std::size_t kSpeedUp = 0x5C;       // up (down below 0); 0x908ccc, read at 0x463a23
constexpr std::size_t kFallFrom = 0x74;      // the height a fall is counted from
constexpr std::size_t kTicks = 0x98;
constexpr std::size_t kHeaderName = 0;
constexpr std::size_t kHeaderMap = 20;
constexpr std::size_t kHeaderText = 20;
constexpr std::size_t kHeaderTicks = 40;
constexpr std::size_t kHeaderSize = 100;
constexpr std::size_t kCalendar = 0xA0;
constexpr std::size_t kExpression = 0x157C; // of a character's face
constexpr std::size_t kFood = 0xBC;
constexpr std::size_t kReputation = 0xD8;
constexpr std::size_t kBribes = 0xDC;
constexpr std::size_t kPilgrimage = 0x5C1C;
constexpr std::size_t kBountiesCollected = 0xF4;
constexpr std::size_t kDeaths = 0xE8;
constexpr std::size_t kPrisonTerms = 0xF0;
constexpr std::size_t kArenaWins = 0x14E;
constexpr std::size_t kFlying = 0x78;
constexpr std::size_t kFollowers = 0x96;
constexpr std::size_t kHand = 0x5BAC;
constexpr std::size_t kWearCountedTo = 0x5BCC;
constexpr std::size_t kBountyKinds = 0x155;
constexpr std::size_t kBountyKilled = 0x158;
constexpr std::size_t kBountyUntil = 0x5BD4;
constexpr std::size_t kLastTown = 0x8B;
constexpr std::size_t kDaysWithoutRest = 0xFC;
constexpr std::size_t kArtifactsFound = 0x15B;
constexpr std::size_t kTavernDrinks = 0x180;
constexpr std::size_t kTavernTips = 0x183;
constexpr std::size_t kGold = 0xE0;
constexpr std::size_t kBankGold = 0xE4;
constexpr std::size_t kQuestBits = 0xFD;
constexpr std::size_t kQuestBytes = 64;
constexpr std::size_t kAutonotes = 0x13D;
constexpr std::size_t kAutonoteBytes = 16;
constexpr std::size_t kCharacters = 0x2C4;
constexpr std::size_t kPartyBuffs = 0x1C4;
constexpr std::array<std::size_t, 2> kHirelings{0x5B34, 0x5B70};
constexpr std::array<std::size_t, 2> kHirelingNames{0xFBFE, 0xFC62};
constexpr std::size_t kHirelingNameLength = 100;
constexpr std::size_t kDayCounters = 0x5BEC;
constexpr std::size_t kRestockAt = 0x5C24;
constexpr std::size_t kUsualGoods = 0x5E6C;
constexpr std::size_t kSpecialGoods = 0x9C1C;
constexpr std::size_t kHirelingPicture = 0x04;
constexpr std::size_t kHirelingFlags = 0x08;
constexpr std::size_t kHirelingProfession = 0x18;
constexpr std::size_t kHirelingActed = 0x34;

constexpr std::size_t kName = 0x01;
constexpr std::size_t kNameLength = 16;
constexpr std::size_t kSex = 0x11;
constexpr std::size_t kClass = 0x12;
constexpr std::size_t kStatistics = 0x14;
constexpr std::size_t kArmorClassBonus = 0x30;
constexpr std::size_t kSkills = 0x60;
constexpr std::size_t kAwards = 0x7F;
constexpr std::size_t kSpells = 0xBF;
constexpr std::size_t kEssences = 0x128;
constexpr std::size_t kItems = 0x144;
constexpr std::size_t kInventory = 0x105C;
constexpr std::size_t kResistances = 0x1254;
constexpr std::size_t kConditions = 0x1380;
constexpr std::size_t kBuffs = 0x1268;
constexpr std::size_t kSkillPoints = 0x1410;
constexpr std::size_t kEquipment = 0x1428;
constexpr std::size_t kSpellbookSchool = 0x152E;
constexpr std::size_t kQuickSpell = 0x152F;
constexpr std::size_t kRecovery = 0x137C;
constexpr std::size_t kEventBits = 0x1530;
constexpr std::size_t kBeaconsAt = 0x158C;
constexpr std::size_t kDivineInterventions = 0x1618;
constexpr std::size_t kArmageddons = 0x1619;

// Reads fields at offsets of a record that is known to be whole, so no read fails.
class Fields {
public:
    explicit Fields(BinaryReader reader) : m_in(std::move(reader)) {}

    template <typename T>
    T at(std::size_t offset) {
        (void)m_in.seek(offset);
        return m_in.read<T>().value();
    }

    template <typename T>
    T next() {
        return m_in.read<T>().value();
    }

    std::string text(std::size_t offset, std::size_t length) {
        (void)m_in.seek(offset);
        return m_in.readFixedString(length).value();
    }

    BaseBonus baseBonus() {
        const auto base = next<std::int16_t>();
        return {.base = base, .bonus = next<std::int16_t>()};
    }

    void seek(std::size_t offset) { (void)m_in.seek(offset); }

private:
    BinaryReader m_in;
};

// The record of a spell at where `in` is.
SavedBuff readBuff(Fields& in) {
    SavedBuff buff;
    buff.expires = in.next<std::int64_t>();
    buff.power = in.next<std::uint16_t>();
    buff.mastery = in.next<std::uint16_t>();
    buff.picture = in.next<std::uint16_t>();
    buff.caster = in.next<std::uint8_t>();
    buff.flags = in.next<std::uint8_t>();
    return buff;
}

SavedItem readItem(Fields& in) {
    SavedItem item;
    item.number = in.next<std::int32_t>();
    item.bonus = in.next<std::int32_t>();
    item.bonusStrength = in.next<std::int32_t>();
    item.special = in.next<std::int32_t>();
    item.charges = in.next<std::int32_t>();
    item.flags = in.next<std::uint32_t>();
    item.bodyLocation = in.next<std::uint8_t>();
    item.maxCharges = in.next<std::uint8_t>();
    item.unknown[0] = in.next<std::uint8_t>();
    item.unknown[1] = in.next<std::uint8_t>();
    return item;
}

SavedCharacter readCharacter(std::span<const std::byte> record, const std::string& source) {
    SavedCharacter c;
    c.record.assign(record.begin(), record.end());
    Fields in(BinaryReader(record, source));
    c.face = in.at<std::uint8_t>(0);
    c.name = in.text(kName, kNameLength);
    c.sex = in.at<std::uint8_t>(kSex);
    c.classIndex = in.at<std::uint8_t>(kClass);
    in.seek(kStatistics);
    for (auto& statistic : c.statistics) {
        statistic = in.baseBonus();
    }
    c.armorClassBonus = in.at<std::int16_t>(kArmorClassBonus);
    c.levelBase = in.next<std::int16_t>();
    c.levelBonus = in.next<std::int16_t>();
    c.ageBonus = in.next<std::int16_t>();
    in.seek(kSkills);
    for (auto& skill : c.skills) {
        skill = in.next<std::uint8_t>();
    }
    in.seek(kAwards);
    for (auto& award : c.awards) {
        award = in.next<std::uint8_t>();
    }
    in.seek(kSpells);
    for (auto& spell : c.spells) {
        spell = in.next<std::uint8_t>();
    }
    in.seek(kEssences);
    for (auto& drunk : c.essences) {
        drunk = in.next<std::int32_t>() != 0;
    }
    in.seek(kItems);
    c.items.reserve(SavedCharacter::kItems);
    for (std::size_t i = 0; i < SavedCharacter::kItems; ++i) {
        c.items.push_back(readItem(in));
    }
    in.seek(kInventory);
    for (auto& cell : c.inventory) {
        cell = in.next<std::int32_t>();
    }
    in.seek(kResistances);
    for (auto& resistance : c.resistances) {
        resistance = in.baseBonus();
    }
    in.seek(kBuffs);
    for (auto& buff : c.buffs) {
        buff = readBuff(in);
    }
    in.seek(kConditions);
    for (auto& condition : c.conditions) {
        condition = in.next<std::int64_t>();
    }
    c.skillPoints = in.at<std::int32_t>(kSkillPoints);
    c.hitPoints = in.next<std::int32_t>();
    c.spellPoints = in.next<std::int32_t>();
    c.birthYear = in.next<std::int32_t>();
    c.experience = in.next<std::int64_t>();
    in.seek(kEquipment);
    for (auto& slot : c.equipment) {
        slot = in.next<std::int32_t>();
    }
    c.spellbookSchool = in.at<std::uint8_t>(kSpellbookSchool);
    c.quickSpell = in.at<std::uint8_t>(kQuickSpell);
    c.recovery = in.at<std::uint16_t>(kRecovery);
    in.seek(kEventBits);
    for (auto& bits : c.eventBits) {
        bits = in.next<std::uint8_t>();
    }
    in.seek(kBeaconsAt);
    for (auto& beacon : c.beacons) {
        beacon.expires = in.next<std::int64_t>();
        for (auto& coordinate : beacon.position) {
            coordinate = in.next<std::int32_t>();
        }
        beacon.yaw = in.next<std::int16_t>();
        beacon.pitch = in.next<std::int16_t>();
        beacon.unknown = in.next<std::int16_t>();
        beacon.map = in.next<std::int16_t>();
    }
    c.divineInterventions = in.at<std::uint8_t>(kDivineInterventions);
    c.armageddons = in.at<std::uint8_t>(kArmageddons);
    return c;
}

// Writes fields at offsets of a record that is known to be whole.
class FieldWriter {
public:
    explicit FieldWriter(std::span<std::byte> bytes) : m_bytes(bytes) {}

    void seek(std::size_t offset) { m_at = offset; }

    template <std::integral T>
    void next(T value) {
        const auto bits = static_cast<std::uint64_t>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            m_bytes[m_at + i] = static_cast<std::byte>((bits >> (8U * i)) & 0xFFU);
        }
        m_at += sizeof(T);
    }

    template <std::integral T>
    void at(std::size_t offset, T value) {
        seek(offset);
        next(value);
    }

    // An i32 the original only asks whether it is 0: one that is set stays as it was.
    void nextFlag(bool set) {
        bool was = false;
        for (std::size_t i = 0; i < sizeof(std::int32_t); ++i) {
            was = was || m_bytes[m_at + i] != std::byte{0};
        }
        if (was == set) {
            m_at += sizeof(std::int32_t);
        } else {
            next<std::int32_t>(set ? 1 : 0);
        }
    }

    // A text and the 0 after it; what stands behind stays.
    void text(std::size_t offset, std::string_view value) {
        seek(offset);
        for (const char c : value) {
            next(static_cast<std::uint8_t>(c));
        }
        next(std::uint8_t{0});
    }

    void next(const BaseBonus& value) {
        next(value.base);
        next(value.bonus);
    }

    void next(const SavedBuff& buff) {
        next(buff.expires);
        next(buff.power);
        next(buff.mastery);
        next(buff.picture);
        next(buff.caster);
        next(buff.flags);
    }

    void next(const SavedItem& item) {
        next(item.number);
        next(item.bonus);
        next(item.bonusStrength);
        next(item.special);
        next(item.charges);
        next(item.flags);
        next(item.bodyLocation);
        next(item.maxCharges);
        next(item.unknown[0]);
        next(item.unknown[1]);
    }

    void next(const SavedBeacon& beacon) {
        next(beacon.expires);
        for (const auto coordinate : beacon.position) {
            next(coordinate);
        }
        next(beacon.yaw);
        next(beacon.pitch);
        next(beacon.unknown);
        next(beacon.map);
    }

    template <typename Range>
    void all(std::size_t offset, const Range& values) {
        seek(offset);
        for (const auto& value : values) {
            next(value);
        }
    }

private:
    std::span<std::byte> m_bytes;
    std::size_t m_at = 0;
};

Result<void> writeCharacter(const SavedCharacter& c, std::span<std::byte> record, const std::string& source) {
    if (c.name.size() >= kNameLength) {
        return makeError(std::format("the name '{}' is longer than {} characters", c.name, kNameLength - 1),
                         source);
    }
    if (c.items.size() != SavedCharacter::kItems) {
        return makeError(std::format("{} items, not {}", c.items.size(), SavedCharacter::kItems), source);
    }
    FieldWriter out(record);
    out.at(0, c.face);
    out.text(kName, c.name);
    out.at(kSex, c.sex);
    out.at(kClass, c.classIndex);
    out.all(kStatistics, c.statistics);
    out.at(kArmorClassBonus, c.armorClassBonus);
    out.next(c.levelBase);
    out.next(c.levelBonus);
    out.next(c.ageBonus);
    out.all(kSkills, c.skills);
    out.all(kAwards, c.awards);
    out.all(kSpells, c.spells);
    out.seek(kEssences);
    for (const bool drunk : c.essences) {
        out.nextFlag(drunk);
    }
    out.all(kItems, c.items);
    out.all(kInventory, c.inventory);
    out.all(kResistances, c.resistances);
    out.all(kBuffs, c.buffs);
    out.all(kConditions, c.conditions);
    out.at(kSkillPoints, c.skillPoints);
    out.next(c.hitPoints);
    out.next(c.spellPoints);
    out.next(c.birthYear);
    out.next(c.experience);
    out.all(kEquipment, c.equipment);
    out.at(kSpellbookSchool, c.spellbookSchool);
    out.at(kQuickSpell, c.quickSpell);
    out.at(kRecovery, c.recovery);
    out.all(kEventBits, c.eventBits);
    out.all(kBeaconsAt, c.beacons);
    out.at(kDivineInterventions, c.divineInterventions);
    out.at(kArmageddons, c.armageddons);
    return {};
}

} // namespace

int SavedCharacter::skillMastery(std::size_t skill) const noexcept {
    const auto value = skills.at(skill);
    if ((value & 0x3F) == 0) {
        return 0;
    }
    if ((value & 0x80) != 0) {
        return 3;
    }
    return (value & 0x40) != 0 ? 2 : 1;
}

Result<SaveHeader> parseSaveHeader(std::span<const std::byte> bytes, const std::string& source) {
    if (bytes.size() < kHeaderMap + kHeaderText) {
        return makeError(std::format("too short: {} bytes, the map's name ends at {}", bytes.size(),
                                     kHeaderMap + kHeaderText),
                         source);
    }
    const auto text = [&bytes](std::size_t offset) {
        std::string out;
        for (std::size_t i = 0; i < kHeaderText && bytes[offset + i] != std::byte{0}; ++i) {
            out.push_back(static_cast<char>(bytes[offset + i]));
        }
        return out;
    };
    SaveHeader header{.name = text(kHeaderName), .map = text(kHeaderMap)};
    if (bytes.size() >= kHeaderTicks + sizeof(std::uint64_t)) {
        header.ticks = Fields(BinaryReader(bytes, source)).at<std::uint64_t>(kHeaderTicks);
    }
    return header;
}

Result<std::vector<std::byte>> writeSaveHeader(const SaveHeader& header, const std::string& source) {
    std::vector<std::byte> bytes(kHeaderSize);
    for (const auto& [at, text] : {std::pair{kHeaderName, &header.name}, {kHeaderMap, &header.map}}) {
        if (text->size() >= kHeaderText) {
            return makeError(std::format("'{}' is too long for a save's header", *text), source);
        }
        std::ranges::transform(*text, bytes.begin() + static_cast<std::ptrdiff_t>(at),
                               [](char c) { return static_cast<std::byte>(c); });
    }
    FieldWriter(bytes).at(kHeaderTicks, header.ticks);
    return bytes;
}

std::vector<std::byte> newPartySave() {
    std::vector<std::byte> bytes(kPartySaveSize);
    FieldWriter out(bytes);
    // The numbers of its body and moves (the same in every save seen).
    out.all(0, std::to_array<std::int32_t>({0xC0, 0xC0, 0xA0, 0xA0, 0x25, 0x19, 0x180, 0x5A, 5}));
    for (std::size_t i = 0; i < 4; ++i) {
        out.at(kCharacters + (i * SavedCharacter::kSize) + kExpression, std::int16_t{1});
    }
    return bytes;
}

std::vector<std::byte> newClockSave() {
    std::vector<std::byte> bytes(40);
    FieldWriter(bytes).all(0, std::to_array<std::int32_t>({1, 1}));
    return bytes;
}

std::vector<std::byte> newOverlaySave() {
    constexpr std::size_t kPictures = 50;
    constexpr std::size_t kPicture = 20;
    constexpr std::size_t kScale = 16; // 16.16
    std::vector<std::byte> bytes((kPictures * kPicture) + 8);
    FieldWriter out(bytes);
    for (std::size_t i = 0; i < kPictures; ++i) {
        out.at((i * kPicture) + kScale, std::int32_t{0x10000});
    }
    return bytes;
}

Result<SavedParty> parsePartySave(std::span<const std::byte> bytes, const std::string& source) {
    if (bytes.size() != kPartySaveSize) {
        return makeError(std::format("{} bytes, party.bin has {}", bytes.size(), kPartySaveSize), source);
    }
    SavedParty party;
    Fields in(BinaryReader(bytes, source));
    for (std::size_t i = 0; i < party.position.size(); ++i) {
        party.position.at(i) = in.at<std::int32_t>(kPosition + (i * sizeof(std::int32_t)));
    }
    party.yaw = in.at<std::int32_t>(kYaw);
    party.pitch = in.at<std::int32_t>(kPitch);
    party.ticks = in.at<std::uint64_t>(kTicks);
    in.seek(kCalendar);
    auto& date = party.date;
    for (auto* part :
         {&date.year, &date.month, &date.week, &date.day, &date.hour, &date.minute, &date.second}) {
        *part = in.next<std::int32_t>();
    }
    party.food = in.at<std::int32_t>(kFood);
    party.gold = in.at<std::int32_t>(kGold);
    party.bankGold = in.at<std::int32_t>(kBankGold);
    party.reputation = in.at<std::int32_t>(kReputation);
    party.bribes = in.at<std::int32_t>(kBribes);
    if (bytes.size() >= kPilgrimage + sizeof(std::int64_t)) {
        party.pilgrimage = in.at<std::int64_t>(kPilgrimage);
        for (std::size_t i = 0; i < party.bounties.size(); ++i) {
            party.bounties.at(i) = {.until = in.at<std::int64_t>(kBountyUntil + (i * sizeof(std::int64_t))),
                                    .kind = in.at<std::uint8_t>(kBountyKinds + i),
                                    .killed = in.at<std::uint8_t>(kBountyKilled + i) != 0};
        }
    }
    party.bountiesCollected = in.at<std::int32_t>(kBountiesCollected);
    party.deaths = in.at<std::int32_t>(kDeaths);
    party.prisonTerms = in.at<std::int32_t>(kPrisonTerms);
    for (std::size_t i = 0; i < party.arenaWins.size(); ++i) {
        party.arenaWins.at(i) = in.at<std::uint8_t>(kArenaWins + i);
    }
    party.flying = in.at<std::int32_t>(kFlying) != 0;
    party.followers = in.at<std::uint8_t>(kFollowers);
    party.lastTown = in.at<std::uint8_t>(kLastTown);
    party.daysWithoutRest = in.at<std::uint8_t>(kDaysWithoutRest);
    for (std::size_t i = 0; i < party.artifactsFound.size(); ++i) {
        party.artifactsFound.at(i) = in.at<std::uint8_t>(kArtifactsFound + i);
    }
    for (std::size_t i = 0; i < party.tavernDrinks.size(); ++i) {
        party.tavernDrinks.at(i) = in.at<std::uint8_t>(kTavernDrinks + i);
    }
    for (std::size_t i = 0; i < party.tavernTips.size(); ++i) {
        party.tavernTips.at(i) = in.at<std::uint8_t>(kTavernTips + i);
    }
    in.seek(kPartyBuffs);
    for (auto& buff : party.buffs) {
        buff = readBuff(in);
    }
    // Bit i, the high bit of a byte first; quest i, note i + 1.
    const auto bitsAt = [&](std::size_t from, std::size_t count, std::int32_t first) {
        std::vector<std::int32_t> set;
        for (std::size_t i = 0; i < count * 8; ++i) {
            if (((std::to_integer<unsigned>(bytes[from + (i / 8)]) >> (7U - (i % 8))) & 1U) != 0) {
                set.push_back(static_cast<std::int32_t>(i) + first);
            }
        }
        return set;
    };
    party.questBits = bitsAt(kQuestBits, kQuestBytes, 0);
    party.autonotes = bitsAt(kAutonotes, kAutonoteBytes, 1);
    for (std::size_t i = 0; i < party.characters.size(); ++i) {
        const auto record = bytes.subspan(kCharacters + (i * SavedCharacter::kSize), SavedCharacter::kSize);
        party.characters[i] = readCharacter(record, std::format("{}: character {}", source, i));
    }
    for (std::size_t i = 0; i < kHirelings.size(); ++i) {
        const std::size_t at = kHirelings.at(i);
        const std::size_t name = kHirelingNames.at(i);
        if (bytes.size() < name + kHirelingNameLength || in.at<std::uint32_t>(at) == 0) {
            continue;
        }
        SavedHireling hired;
        for (std::size_t c = 0; c < kHirelingNameLength && bytes[name + c] != std::byte{0}; ++c) {
            hired.name.push_back(static_cast<char>(bytes[name + c]));
        }
        hired.picture = in.at<std::uint32_t>(at + kHirelingPicture);
        hired.flags = in.at<std::uint32_t>(at + kHirelingFlags);
        hired.profession = in.at<std::uint32_t>(at + kHirelingProfession);
        hired.acted = in.at<std::uint32_t>(at + kHirelingActed) != 0;
        party.hirelings.at(i) = std::move(hired);
    }
    in.seek(kHand);
    party.hand = readItem(in);
    party.wearCountedTo = in.at<std::uint64_t>(kWearCountedTo);
    in.seek(kDayCounters);
    for (auto& began : party.dayCounters) {
        began = in.next<std::int64_t>();
    }
    in.seek(kRestockAt);
    for (auto& due : party.restockAt) {
        due = in.next<std::int64_t>();
    }
    in.seek(kUsualGoods);
    for (auto& item : party.usualGoods) {
        item = readItem(in);
    }
    in.seek(kSpecialGoods);
    for (auto& item : party.specialGoods) {
        item = readItem(in);
    }
    return party;
}

Result<std::vector<std::byte>> writePartySave(const SavedParty& party, std::span<const std::byte> base,
                                              const std::string& source) {
    if (base.size() != kPartySaveSize) {
        return makeError(std::format("{} bytes, party.bin has {}", base.size(), kPartySaveSize), source);
    }
    if (party.usualGoods.size() != SavedParty::kShops * SavedParty::kShelf ||
        party.specialGoods.size() != SavedParty::kTradingHouses * SavedParty::kShelf) {
        return makeError("the goods of the shops are not as many as party.bin has places for", source);
    }
    std::vector<std::byte> bytes(base.begin(), base.end());
    FieldWriter out(bytes);
    for (const std::size_t at : {kPosition, kDrawnPosition}) {
        out.all(at, party.position);
        out.next(party.yaw);
        out.next(party.pitch);
    }
    // Saved standing: a speed kept from the base (a new game's party falls
    // at -50) has the original shake the view till a jump.
    out.at(kSpeedUp, std::int32_t{0});
    out.at(kFallFrom, party.position[2]);
    out.at(kTicks, party.ticks);
    const auto& date = party.date;
    out.all(kCalendar,
            std::array{date.year, date.month, date.week, date.day, date.hour, date.minute, date.second});
    out.at(kFood, party.food);
    out.at(kGold, party.gold);
    out.at(kBankGold, party.bankGold);
    out.at(kReputation, party.reputation);
    out.at(kBribes, party.bribes);
    out.at(kPilgrimage, party.pilgrimage);
    for (std::size_t i = 0; i < party.bounties.size(); ++i) {
        const auto& bounty = party.bounties.at(i);
        out.at(kBountyUntil + (i * sizeof(std::int64_t)), bounty.until);
        out.at(kBountyKinds + i, bounty.kind);
        out.at(kBountyKilled + i, static_cast<std::uint8_t>(bounty.killed ? 1 : 0));
    }
    out.at(kBountiesCollected, party.bountiesCollected);
    out.at(kDeaths, party.deaths);
    out.at(kPrisonTerms, party.prisonTerms);
    for (std::size_t i = 0; i < party.arenaWins.size(); ++i) {
        out.at(kArenaWins + i, party.arenaWins.at(i));
    }
    out.seek(kFlying);
    out.nextFlag(party.flying);
    out.at(kFollowers, party.followers);
    out.seek(kHand);
    out.next(party.hand);
    out.at(kWearCountedTo, party.wearCountedTo);
    out.at(kLastTown, static_cast<std::uint8_t>(party.lastTown));
    out.at(kDaysWithoutRest, static_cast<std::uint8_t>(std::clamp(party.daysWithoutRest, 0, 0xFF)));
    out.all(kArtifactsFound, party.artifactsFound);
    out.all(kTavernDrinks, party.tavernDrinks);
    out.all(kTavernTips, party.tavernTips);
    out.all(kPartyBuffs, party.buffs);
    out.all(kDayCounters, party.dayCounters);
    out.all(kRestockAt, party.restockAt);
    out.all(kUsualGoods, party.usualGoods);
    out.all(kSpecialGoods, party.specialGoods);
    // As parsePartySave reads them.
    const auto setBits = [&](std::size_t from, std::size_t count, std::int32_t first,
                             std::span<const std::int32_t> set) {
        std::ranges::fill(std::span(bytes).subspan(from, count), std::byte{0});
        return std::ranges::all_of(set, [&](std::int32_t number) {
            const auto bit = static_cast<std::size_t>(number - first);
            if (number < first || bit >= count * 8) {
                return false;
            }
            bytes[from + (bit / 8)] |= static_cast<std::byte>(0x80U >> (bit % 8));
            return true;
        });
    };
    if (!setBits(kQuestBits, kQuestBytes, 0, party.questBits) ||
        !setBits(kAutonotes, kAutonoteBytes, 1, party.autonotes)) {
        return makeError("a quest bit or an auto note party.bin has no place for", source);
    }
    for (std::size_t i = 0; i < party.characters.size(); ++i) {
        const auto record =
            std::span(bytes).subspan(kCharacters + (i * SavedCharacter::kSize), SavedCharacter::kSize);
        if (auto written =
                writeCharacter(party.characters.at(i), record, std::format("{}: character {}", source, i));
            !written) {
            return written.error();
        }
    }
    for (std::size_t i = 0; i < kHirelings.size(); ++i) {
        const std::size_t at = kHirelings.at(i);
        const auto& hired = party.hirelings.at(i);
        out.seek(at);
        out.nextFlag(hired.has_value());
        if (!hired) {
            continue;
        }
        if (hired->name.size() >= kHirelingNameLength) {
            return makeError(std::format("the hireling's name '{}' is too long", hired->name), source);
        }
        out.text(kHirelingNames.at(i), hired->name);
        out.at(at + kHirelingPicture, hired->picture);
        out.at(at + kHirelingFlags, hired->flags);
        out.at(at + kHirelingProfession, hired->profession);
        out.seek(at + kHirelingActed);
        out.nextFlag(hired->acted);
    }
    return bytes;
}

std::optional<std::size_t> SavedParty::placeOfHouse(std::uint32_t house) noexcept {
    if (house < kShops) {
        return house;
    }
    if (house >= kShops + kGuildShift && house < kTradingHouses + kGuildShift) {
        return house - kGuildShift;
    }
    return std::nullopt;
}

std::uint32_t SavedParty::houseOfPlace(std::size_t place) noexcept {
    const auto at = static_cast<std::uint32_t>(place);
    return place < kShops ? at : at + kGuildShift;
}

} // namespace mm6r::data
