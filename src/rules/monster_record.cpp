#include "mm6r/rules/monster_record.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <format>
#include <optional>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// The fields of a record, as the exe lays them.
class Fields {
public:
    explicit Fields(std::span<const std::byte> record) : m_record(record) {}

    [[nodiscard]] int byte(std::size_t at) const { return std::to_integer<int>(m_record[at]); }
    [[nodiscard]] int half(std::size_t at) const { return number<std::int16_t>(at); }
    [[nodiscard]] int whole(std::size_t at) const { return number<std::int32_t>(at); }
    [[nodiscard]] data::Dice dice(std::size_t at) const {
        return {.count = byte(at), .sides = byte(at + 1), .bonus = byte(at + 2)};
    }

private:
    template <typename T>
    [[nodiscard]] int number(std::size_t at) const {
        T value{};
        std::memcpy(&value, m_record.subspan(at, sizeof(T)).data(), sizeof(T));
        return value;
    }

    std::span<const std::byte> m_record;
};

// The word of the code `code`; `otherwise` for one the list does not know.
std::string wordOf(const std::vector<std::string>& words, std::size_t code, const std::string& otherwise) {
    return code < words.size() ? words[code] : otherwise;
}

char lower(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

// The code of `word`, in any letter case; 0 for one the list does not know.
std::size_t codeOf(const std::vector<std::string>& words, std::string_view word) {
    const auto found = std::ranges::find_if(
        words, [word](const std::string& one) { return std::ranges::equal(one, word, {}, lower, lower); });
    return found != words.end() ? static_cast<std::size_t>(found - words.begin()) : 0;
}

// The mastery's bits over the skill of a spell.
constexpr int kExpert = 0x40;
constexpr int kMaster = 0x80;
constexpr int kImmune = 200;

} // namespace

Result<MonsterRecordRules> parseMonsterRecordRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    MonsterRecordRules out;
    const auto entry = root.find("monsterRecord");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: monsterRecord", source);
    if (!entry->is_object()) {
        return makeError("an object is required", where);
    }
    const auto words = [&](const char* key, std::vector<std::string>& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_array() || found->empty() ||
            !std::ranges::all_of(*found, [](const nlohmann::json& one) { return one.is_string(); })) {
            return false;
        }
        into = found->get<std::vector<std::string>>();
        return true;
    };
    const auto first = entry->find("firstItemKind");
    const auto letters = entry->find("preferences");
    if (!words("attackKinds", out.attackKinds) || !words("firstMissiles", out.firstMissiles) ||
        !words("secondMissiles", out.secondMissiles) || !words("bonuses", out.bonuses) ||
        !words("moves", out.moves) || !words("ais", out.ais) || !words("itemKinds", out.itemKinds) ||
        first == entry->end() || !first->is_number_unsigned() || letters == entry->end() ||
        !letters->is_string()) {
        return makeError("attackKinds, firstMissiles, secondMissiles, bonuses, moves, ais and itemKinds of "
                         "words, a firstItemKind and the letters of preferences are required",
                         where);
    }
    out.firstItemKind = first->get<std::size_t>();
    out.preferences = letters->get<std::string>();
    return out;
}

data::MonsterKind kindOfRecord(const MonsterRecordRules& rules,
                               const std::map<std::string, int, std::less<>>& spellWords,
                               std::span<const std::byte> record, const data::MonsterKind& table) {
    constexpr std::size_t kLevel = 0x35;
    if (record.size() < kMonsterRecordTo || rules.attackKinds.empty()) {
        return table;
    }
    const Fields in(record);
    const auto code = [&in](std::size_t at) { return static_cast<std::size_t>(in.byte(at)); };
    if (in.byte(kLevel) == 0) {
        return table;
    }
    data::MonsterKind out = table;
    out.level = in.byte(kLevel);
    out.treasure = {.chance = in.byte(0x36),
                    .gold = {.count = in.byte(0x37), .sides = in.byte(0x38), .bonus = 0},
                    .itemLevel = in.byte(0x39),
                    .itemKind = {}};
    if (const auto kind = code(0x3A); kind >= rules.firstItemKind) {
        out.treasure.itemKind = wordOf(rules.itemKinds, kind - rules.firstItemKind, {});
    }
    out.flies = in.byte(0x3B) != 0;
    out.move = wordOf(rules.moves, code(0x3C), table.move);
    out.ai = wordOf(rules.ais, code(0x3D), table.ai);
    out.preference.clear();
    for (std::size_t bit = 0; bit < rules.preferences.size(); ++bit) {
        if (((code(0x3F) >> bit) & 1u) != 0) {
            out.preference += rules.preferences[bit];
        }
    }
    if (const int targets = in.byte(0x56); targets > 1) {
        out.preference += std::to_string(targets);
    }
    out.bonus = wordOf(rules.bonuses, code(0x40), table.bonus);
    out.bonusTimes = in.byte(0x41);
    out.attack = {.type = wordOf(rules.attackKinds, code(0x42), table.attack.type),
                  .damage = in.dice(0x43),
                  .missile = wordOf(rules.firstMissiles, code(0x46), table.attack.missile)};
    out.secondAttackPercent = in.byte(0x47);
    out.secondAttack = {.type = wordOf(rules.attackKinds, code(0x48), table.secondAttack.type),
                        .damage = in.dice(0x49),
                        .missile = wordOf(rules.secondMissiles, code(0x4C), table.secondAttack.missile)};
    out.spellPercent = in.byte(0x4D);
    out.spell.clear();
    const int spell = in.byte(0x4E);
    if (const auto named =
            std::ranges::find_if(spellWords, [spell](const auto& one) { return one.second == spell; });
        named != spellWords.end()) {
        out.spell = named->first;
    }
    const int skill = in.byte(0x4F);
    out.spellMastery = 'N';
    if (skill >= kMaster) {
        out.spellMastery = 'M';
    } else if (skill >= kExpert) {
        out.spellMastery = 'E';
    }
    out.spellSkill = skill % kExpert;
    for (std::size_t i = 0; i < out.resistances.size(); ++i) {
        const int resistance = in.byte(0x50 + i);
        out.resistances.at(i) = resistance == kImmune ? std::nullopt : std::optional(resistance);
    }
    out.quest = in.half(0x58);
    out.hitPoints = in.whole(0x5C);
    out.armorClass = in.whole(0x60);
    return out;
}

void writeKindRecord(const MonsterRecordRules& rules,
                     const std::map<std::string, int, std::less<>>& spellWords, const data::MonsterKind& kind,
                     std::span<std::byte> record) {
    if (record.size() < kMonsterNumbersTo) {
        return;
    }
    const auto byte = [record](std::size_t at, auto value) {
        record[at] = static_cast<std::byte>(static_cast<std::uint8_t>(value));
    };
    const auto whole = [record](std::size_t at, std::int32_t value) {
        std::memcpy(record.subspan(at, sizeof(value)).data(), &value, sizeof(value));
    };
    const auto dice = [&byte](std::size_t at, const data::Dice& value) {
        byte(at, value.count);
        byte(at + 1, value.sides);
        byte(at + 2, value.bonus);
    };
    byte(0x34, kind.number);
    byte(0x35, kind.level);
    byte(0x36, kind.treasure.chance);
    byte(0x37, kind.treasure.gold.count);
    byte(0x38, kind.treasure.gold.sides);
    byte(0x39, kind.treasure.itemLevel);
    byte(0x3A, kind.treasure.itemKind.empty()
                   ? 0
                   : rules.firstItemKind + codeOf(rules.itemKinds, kind.treasure.itemKind));
    byte(0x3B, kind.flies ? 1 : 0);
    byte(0x3C, codeOf(rules.moves, kind.move));
    byte(0x3D, codeOf(rules.ais, kind.ai));
    byte(0x3E, kind.hostility);
    int preference = 0;
    int targets = 0; // as the exe leaves it without a number
    for (const char c : kind.preference) {
        if (std::isdigit(static_cast<unsigned char>(c)) != 0) {
            targets = c - '0';
        } else if (const auto bit = rules.preferences.find(lower(c)); bit != std::string::npos) {
            preference |= 1 << bit;
        }
    }
    byte(0x3F, preference);
    byte(0x40, codeOf(rules.bonuses, kind.bonus));
    byte(0x41, kind.bonusTimes);
    byte(0x42, codeOf(rules.attackKinds, kind.attack.type));
    dice(0x43, kind.attack.damage);
    byte(0x46, codeOf(rules.firstMissiles, kind.attack.missile));
    byte(0x47, kind.secondAttackPercent);
    byte(0x48, codeOf(rules.attackKinds, kind.secondAttack.type));
    dice(0x49, kind.secondAttack.damage);
    byte(0x4C, codeOf(rules.secondMissiles, kind.secondAttack.missile));
    byte(0x4D, kind.spellPercent);
    const std::string_view spell = std::string_view(kind.spell).substr(0, kind.spell.find_first_of(" ,"));
    const auto known = std::ranges::find_if(spellWords, [spell](const auto& one) {
        return std::ranges::equal(one.first, spell, {}, lower, lower);
    });
    byte(0x4E, known != spellWords.end() ? known->second : 0);
    int skill = kind.spellSkill;
    if (kind.spellMastery == 'M') {
        skill |= kMaster;
    } else if (kind.spellMastery == 'E') {
        skill |= kExpert;
    }
    byte(0x4F, skill);
    for (std::size_t i = 0; i < kind.resistances.size(); ++i) {
        byte(0x50 + i, kind.resistances.at(i).value_or(kImmune));
    }
    byte(0x56, targets);
    const auto quest = static_cast<std::int16_t>(kind.quest);
    std::memcpy(record.subspan(0x58, sizeof(quest)).data(), &quest, sizeof(quest));
    whole(0x5C, kind.hitPoints);
    whole(0x60, kind.armorClass);
    whole(0x64, kind.experience);
    whole(0x68, kind.speed);
}

} // namespace mm6r::rules
