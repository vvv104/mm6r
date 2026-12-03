#include "mm6r/data/monster_table.h"

#include <algorithm>
#include <cctype>
#include <cstddef>

namespace mm6r::data {

namespace {

enum Column : std::size_t {
    kNumber,
    kPicture,
    kName,
    kLevel,
    kHitPoints,
    kArmorClass,
    kExperience,
    kTreasure,
    kQuest,
    kFlies,
    kMove,
    kAi,
    kHostility,
    kSpeed,
    kRecovery,
    kPreference,
    kBonus,
    kAttackType,
    kAttackDamage,
    kAttackMissile,
    kSecondAttackPercent,
    kSecondAttackType,
    kSecondAttackDamage,
    kSecondAttackMissile,
    kSpellPercent,
    kSpell,
    kFirstResistance,
};

char lower(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool isDigit(char c) {
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

// The number a text begins with, as the C library's atoi reads it: spaces,
// a sign, digits up to the first other character; 0 if none.
int leadingNumber(std::string_view text) {
    std::size_t at = 0;
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at])) != 0) {
        ++at;
    }
    bool negative = false;
    if (at < text.size() && (text[at] == '-' || text[at] == '+')) {
        negative = text[at] == '-';
        ++at;
    }
    int value = 0;
    for (; at < text.size() && isDigit(text[at]); ++at) {
        constexpr int kTen = 10;
        value = (value * kTen) + (text[at] - '0');
    }
    return negative ? -value : value;
}

std::string_view after(std::string_view text, std::size_t at) {
    return at + 1 < text.size() ? text.substr(at + 1) : std::string_view();
}

// "1,080" as the exe reads it: the thousands before the first comma.
int thousands(std::string_view text) {
    const auto comma = text.find(',');
    if (comma == std::string_view::npos) {
        return leadingNumber(text);
    }
    constexpr int kThousand = 1000;
    return (leadingNumber(text.substr(0, comma)) * kThousand) + leadingNumber(after(text, comma));
}

std::size_t findLower(std::string_view text, char c) {
    const auto found = std::ranges::find_if(text, [c](char one) { return lower(one) == c; });
    return found == text.end() ? std::string_view::npos : static_cast<std::size_t>(found - text.begin());
}

MonsterKind::Treasure treasureOf(std::string_view text) {
    MonsterKind::Treasure out;
    const auto percent = text.find('%');
    const auto dice = findLower(text, 'd');
    const auto level = findLower(text, 'l');
    if (percent == std::string_view::npos && dice == std::string_view::npos &&
        level == std::string_view::npos) {
        return out;
    }
    constexpr int kAlways = 100;
    out.chance = percent != std::string_view::npos ? leadingNumber(text) : kAlways;
    if (dice != std::string_view::npos) {
        out.gold.count = percent != std::string_view::npos && percent < dice
                             ? leadingNumber(after(text, percent))
                             : leadingNumber(text);
        out.gold.sides = leadingNumber(after(text, dice));
    }
    if (level != std::string_view::npos && level + 1 < text.size()) {
        out.itemLevel = text[level + 1] - '0';
        out.itemKind = std::string(after(text, level + 1));
    }
    return out;
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    while (!text.empty() && text.back() == ' ') {
        text.remove_suffix(1);
    }
    return text;
}

MonsterKind::Attack attackOf(std::string_view type, std::string_view damage, std::string_view missile) {
    return {.type = std::string(type),
            .damage = parseDice(damage).value_or(Dice{}),
            .missile = std::string(missile)};
}

void readSpell(std::string_view text, MonsterKind& kind) {
    const auto first = text.find(',');
    const auto second = first == std::string_view::npos ? first : text.find(',', first + 1);
    if (second == std::string_view::npos) {
        return;
    }
    const auto mastery = trimmed(text.substr(first + 1, second - first - 1));
    kind.spell = std::string(trimmed(text.substr(0, first)));
    kind.spellMastery =
        mastery.empty() ? 'N' : static_cast<char>(std::toupper(static_cast<unsigned char>(mastery[0])));
    kind.spellSkill = leadingNumber(after(text, second));
}

MonsterKind kindOf(const TabTable& table, std::size_t r) {
    // The first empty cell ends the row (read from the exe).
    std::size_t cells = 0;
    while (!table.cell(r, cells).empty()) {
        ++cells;
    }
    const auto cell = [&](std::size_t column) {
        return column < cells ? table.cell(r, column) : std::string_view();
    };
    const auto has = [&](std::size_t column) { return column < cells; };

    MonsterKind kind;
    kind.number = leadingNumber(cell(kNumber));
    kind.picture = std::string(cell(kPicture));
    kind.name = std::string(cell(kName));
    kind.level = leadingNumber(cell(kLevel));
    kind.hitPoints = thousands(cell(kHitPoints));
    kind.armorClass = leadingNumber(cell(kArmorClass));
    kind.experience = thousands(cell(kExperience));
    kind.treasure = treasureOf(cell(kTreasure));
    kind.quest = leadingNumber(cell(kQuest));
    kind.flies = has(kFlies) && lower(cell(kFlies)[0]) == 'y';
    kind.move = std::string(cell(kMove));
    kind.ai = std::string(cell(kAi));
    kind.hostility = leadingNumber(cell(kHostility));
    kind.speed = leadingNumber(cell(kSpeed));
    kind.recovery = leadingNumber(cell(kRecovery));
    kind.preference = std::string(cell(kPreference));
    const std::string_view bonus = cell(kBonus);
    const auto times = findLower(bonus, 'x');
    kind.bonus = std::string(trimmed(bonus.substr(0, times)));
    if (times != std::string_view::npos) {
        kind.bonusTimes = leadingNumber(after(bonus, times));
    }
    kind.attack = attackOf(cell(kAttackType), cell(kAttackDamage), cell(kAttackMissile));
    kind.secondAttackPercent = leadingNumber(cell(kSecondAttackPercent));
    kind.secondAttack =
        attackOf(cell(kSecondAttackType), cell(kSecondAttackDamage), cell(kSecondAttackMissile));
    kind.spellPercent = leadingNumber(cell(kSpellPercent));
    readSpell(cell(kSpell), kind);
    for (std::size_t i = 0; i < kind.resistances.size(); ++i) {
        const std::string_view resistance = cell(kFirstResistance + i);
        if (!resistance.empty() && lower(resistance[0]) == 'i') {
            kind.resistances.at(i) = std::nullopt;
        } else {
            kind.resistances.at(i) = leadingNumber(resistance);
        }
    }
    return kind;
}

} // namespace

std::optional<Dice> parseDice(std::string_view cell) {
    const auto dice = findLower(cell, 'd');
    const auto plus = cell.find('+');
    Dice out;
    if (dice != std::string_view::npos) {
        out.count = leadingNumber(cell.substr(0, dice));
        out.sides = leadingNumber(after(cell, dice));
    } else if (!cell.empty() && isDigit(cell[0])) {
        out.count = leadingNumber(cell);
        out.sides = 1;
    } else {
        return std::nullopt;
    }
    if (plus != std::string_view::npos) {
        out.bonus = leadingNumber(after(cell, plus));
    }
    return out;
}

MonsterTable MonsterTable::parse(const TabTable& table) {
    MonsterTable out;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const std::string_view number = table.cell(r, kNumber);
        if (!number.empty() && std::ranges::all_of(number, isDigit)) {
            out.m_kinds.push_back(kindOf(table, r));
        }
    }
    return out;
}

const MonsterKind* MonsterTable::byNumber(int number) const noexcept {
    const auto found = std::ranges::find(m_kinds, number, &MonsterKind::number);
    return found == m_kinds.end() ? nullptr : &*found;
}

} // namespace mm6r::data
