#include "mm6r/data/party_save.h"

#include "mm6r/data/binary_reader.h"

#include <array>
#include <format>
#include <utility>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

// Offsets in party.bin and in a character's record (03-data-formats.md).
constexpr std::size_t kPosition = 0x28;
constexpr std::size_t kYaw = 0x34;
constexpr std::size_t kTicks = 0x98;
constexpr std::size_t kHeaderName = 0;
constexpr std::size_t kHeaderMap = 20;
constexpr std::size_t kHeaderText = 20;
constexpr std::size_t kFood = 0xBC;
constexpr std::size_t kReputation = 0xD8;
constexpr std::size_t kBribes = 0xDC;
constexpr std::size_t kPilgrimage = 0x5C1C;
constexpr std::size_t kBountiesCollected = 0xF4;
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
    (void)in.next<std::uint16_t>(); // its picture on the screen, ours not the exe's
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
    return c;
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
    return SaveHeader{.name = text(kHeaderName), .map = text(kHeaderMap)};
}

Result<SavedParty> parsePartySave(std::span<const std::byte> bytes, const std::string& source) {
    constexpr std::size_t kEnd = kCharacters + (4 * SavedCharacter::kSize);
    if (bytes.size() < kEnd) {
        return makeError(std::format("too short: {} bytes, the characters end at {}", bytes.size(), kEnd),
                         source);
    }
    SavedParty party;
    Fields in(BinaryReader(bytes, source));
    for (std::size_t i = 0; i < party.position.size(); ++i) {
        party.position.at(i) = in.at<std::int32_t>(kPosition + (i * sizeof(std::int32_t)));
    }
    party.yaw = in.at<std::int32_t>(kYaw);
    party.ticks = in.at<std::uint64_t>(kTicks);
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
    party.lastTown = in.at<std::uint8_t>(kLastTown);
    party.daysWithoutRest = in.at<std::int32_t>(kDaysWithoutRest);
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
    return party;
}

std::vector<std::uint32_t> savedFollowers(std::span<const std::byte> bytes) {
    constexpr std::size_t kRecord = 0x3C;
    constexpr std::size_t kFlags = 8;
    constexpr std::byte kWithParty{0x80};
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; (i + 1) * kRecord <= bytes.size(); ++i) {
        if ((bytes[(i * kRecord) + kFlags] & kWithParty) != std::byte{0}) {
            out.push_back(static_cast<std::uint32_t>(i));
        }
    }
    return out;
}

} // namespace mm6r::data
