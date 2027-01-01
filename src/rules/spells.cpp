#include "mm6r/rules/spells.h"

#include "mm6r/data/item_table.h"

#include <cctype>
#include <charconv>
#include <string>
#include <system_error>

namespace mm6r::rules {

std::optional<int> bookSpell(const data::Item& item) {
    // A book (its equip stat Book); a scroll names its spell the same way.
    return item.equipStat == "Book" ? namedSpell(item) : std::nullopt;
}

std::optional<int> namedSpell(const data::Item& item) {
    const std::string_view mod = item.mod1;
    if (mod.size() < 2 || (mod[0] != 'S' && mod[0] != 's')) {
        return std::nullopt;
    }
    int spell = 0;
    const auto [end, error] = std::from_chars(mod.data() + 1, mod.data() + mod.size(), spell);
    if (error != std::errc{} || end != mod.data() + mod.size() || spell < 1) {
        return std::nullopt;
    }
    return spell;
}

Reading readBook(Character& character, const CharacterRules& rules, const GuildRules& guilds, int spell) {
    if (spell < 1 || guilds.spellsPerSchool <= 0) {
        return Reading::NoSkill;
    }
    const auto school = static_cast<std::size_t>((spell - 1) / guilds.spellsPerSchool);
    const auto skill = school < guilds.schools.size() ? rules.skillIndex(guilds.schools[school]) : -1;
    if (skill < 0 || static_cast<std::size_t>(skill) >= character.skills.size() ||
        character.skills[static_cast<std::size_t>(skill)].mastery == Mastery::None) {
        return Reading::NoSkill;
    }
    const auto at = static_cast<std::size_t>(spell) - 1;
    if (character.spells.size() <= at) {
        character.spells.resize(at + 1, 0);
    }
    if (character.spells[at] != 0) {
        return Reading::Known;
    }
    character.spells[at] = 1;
    return Reading::Learned;
}

BookStanding bookStanding(const Character& character, const CharacterRules& rules, const GuildRules& guilds,
                          int spell) {
    if (spell < 1 || guilds.spellsPerSchool <= 0) {
        return BookStanding::Never;
    }
    const auto at = static_cast<std::size_t>(spell) - 1;
    if (at < character.spells.size() && character.spells[at] != 0) {
        return BookStanding::Known;
    }
    const auto school = static_cast<std::size_t>((spell - 1) / guilds.spellsPerSchool);
    if (school >= guilds.schools.size()) {
        return BookStanding::Never;
    }
    const auto& key = guilds.schools[school];
    const int skill = rules.skillIndex(key);
    if (skill >= 0 && static_cast<std::size_t>(skill) < character.skills.size() &&
        character.skills[static_cast<std::size_t>(skill)].mastery != Mastery::None) {
        return BookStanding::Learnable;
    }
    return canLearn(character, rules, key) ? BookStanding::NeedsSkill : BookStanding::Never;
}

std::optional<std::vector<UserOfItem>> itemUses(const data::Item& item, std::span<const Character> characters,
                                                const CharacterRules& rules, const GuildRules& guilds) {
    std::vector<UserOfItem> uses;
    uses.reserve(characters.size());
    if (const auto spell = bookSpell(item)) {
        for (const auto& character : characters) {
            const auto standing = bookStanding(character, rules, guilds, *spell);
            UserOfItem use = UserOfItem::Never;
            if (standing == BookStanding::Learnable) {
                use = UserOfItem::Now;
            } else if (standing == BookStanding::NeedsSkill) {
                use = UserOfItem::OnceLearnt;
            }
            uses.push_back(use);
        }
        return uses;
    }
    // Its skill group as a key of the rules; Club and Misc name none.
    std::string key;
    for (const char c : item.skillGroup) {
        key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (rules.skillIndex(key) < 0) {
        return std::nullopt;
    }
    for (const auto& character : characters) {
        UserOfItem use = UserOfItem::Never;
        if (hasSkillFor(character, rules, item)) {
            use = UserOfItem::Now;
        } else if (canLearn(character, rules, key)) {
            use = UserOfItem::OnceLearnt;
        }
        uses.push_back(use);
    }
    return uses;
}

} // namespace mm6r::rules
