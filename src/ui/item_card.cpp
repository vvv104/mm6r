#include "mm6r/ui/item_card.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <string_view>
#include <utility>

namespace mm6r::ui {

namespace {

// GLOBAL.TXT (read from the exe): Armor, Attack, Broken Item, Damage, Shoot,
// Special, Not Identified, "Type: %s", Charges, Value.
constexpr std::size_t kArmorText = 11;
constexpr std::size_t kAttackText = 18;
constexpr std::size_t kBrokenText = 32;
constexpr std::size_t kDamageText = 53;
constexpr std::size_t kShootText = 203;
constexpr std::size_t kSpecialText = 210;
constexpr std::size_t kNotIdentifiedText = 232;
constexpr std::size_t kTypeText = 463;
constexpr std::size_t kChargesText = 464;
constexpr std::size_t kValueText = 465;

bool equals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        if (lower(a[i]) != lower(b[i])) {
            return false;
        }
    }
    return true;
}

template <std::size_t N>
bool oneOf(std::string_view stat, const std::array<std::string_view, N>& stats) {
    return std::ranges::any_of(stats, [&](std::string_view one) { return equals(stat, one); });
}

// The kinds of items whose card writes attack and damage, shooting and
// damage, or armor (read from the exe).
constexpr std::array<std::string_view, 3> kMelee{"Weapon", "Weapon2", "Weapon1or2"};
constexpr std::array<std::string_view, 9> kArmor{"Armor",     "Shield", "Helm", "Belt",  "Cloak",
                                                 "Gauntlets", "Boots",  "Ring", "Amulet"};

// `pattern` with its first %s `value`.
std::string filled(std::string_view pattern, std::string_view value) {
    const auto at = pattern.find("%s");
    if (at == std::string_view::npos) {
        return std::string(pattern);
    }
    return std::string(pattern.substr(0, at)) + std::string(value) + std::string(pattern.substr(at + 2));
}

// The dice of a weapon's Mod1 ("3d3"): their count and sides.
std::pair<int, int> dice(std::string_view mod1) {
    const auto d = mod1.find_first_of("dD");
    if (d == std::string_view::npos) {
        return {data::cellNumber(mod1).value_or(0), 0};
    }
    return {data::cellNumber(mod1.substr(0, d)).value_or(0),
            data::cellNumber(mod1.substr(d + 1)).value_or(0)};
}

} // namespace

ItemCard itemCard(const rules::CharacterItem& item, const data::Item& kind, std::string title, int value,
                  const ItemCardTexts& texts) {
    const auto text = [&](std::size_t number) {
        return texts.global != nullptr ? std::string(texts.global->at(number)) : std::string();
    };
    ItemCard card;
    card.picture = kind.picture;
    card.title = std::move(title);
    // Of no difficulty an item is known at once (the exe's).
    const bool identified = (item.flags & rules::kIdentified) != 0 || kind.difficulty == 0;
    if ((item.flags & rules::kBroken) != 0) {
        card.state = ItemCard::State::Broken;
        card.status = text(kBrokenText);
        return card;
    }
    if (!identified) {
        card.state = ItemCard::State::NotIdentified;
        card.status = text(kNotIdentifiedText);
        return card;
    }
    card.lines.push_back(filled(text(kTypeText), kind.unidentifiedName));
    const bool missile = equals(kind.equipStat, "Missile");
    if (missile || oneOf(kind.equipStat, kMelee)) {
        const auto [count, sides] = dice(kind.mod1);
        auto line = std::format("{}: +{}   {}: {}d{}", text(missile ? kShootText : kAttackText), kind.mod2,
                                text(kDamageText), count, sides);
        if (kind.mod2 != 0) {
            line += std::format(" +{}", kind.mod2);
        }
        card.lines.push_back(std::move(line));
    } else if (oneOf(kind.equipStat, kArmor)) {
        if (const auto armor = dice(kind.mod1).first; armor != 0) {
            card.lines.push_back(std::format("{}: +{}", text(kArmorText), armor + kind.mod2));
        }
    }
    // Gold's amount is its special: no bonus is written for it.
    const bool gold = equals(kind.equipStat, "Gold") && item.special != 0;
    if (!gold) {
        const auto index = [](std::int32_t number, std::size_t size) {
            return number > 0 && std::cmp_less_equal(number, size) ? static_cast<std::size_t>(number) - 1
                                                                   : size;
        };
        if (item.bonus != 0) {
            const auto* bonuses = texts.standard;
            if (bonuses != nullptr && index(item.bonus, bonuses->bonuses.size()) < bonuses->bonuses.size()) {
                card.lines.push_back(
                    std::format("{}: {} +{}", text(kSpecialText),
                                bonuses->bonuses[index(item.bonus, bonuses->bonuses.size())].statistic,
                                item.bonusStrength));
            }
        } else if (item.special != 0) {
            const auto* bonuses = texts.special;
            if (bonuses != nullptr &&
                index(item.special, bonuses->bonuses.size()) < bonuses->bonuses.size()) {
                card.lines.push_back(
                    std::format("{}: {}", text(kSpecialText),
                                bonuses->bonuses[index(item.special, bonuses->bonuses.size())].description));
            }
        } else if (item.charges != 0) {
            card.lines.push_back(std::format("{}: {}", text(kChargesText), item.charges));
        }
    }
    card.notes = kind.notes;
    card.value = std::format("{}: {}", text(kValueText), value);
    return card;
}

} // namespace mm6r::ui
