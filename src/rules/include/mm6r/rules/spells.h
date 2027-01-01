#pragma once

#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/shop.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::data {
struct Item;
} // namespace mm6r::data

namespace mm6r::rules {

// The spell a spellbook (equip stat Book) teaches (its Mod1 "S<n>",
// ITEMS.TXT): 1 to 99; nullopt for another item (a scroll names its spell so
// too, but is not read).
[[nodiscard]] std::optional<int> bookSpell(const data::Item& item);
// The spell the Mod1 "S<n>" of any item names (a book, a scroll, a wand).
[[nodiscard]] std::optional<int> namedSpell(const data::Item& item);

// What reading a spellbook of `spell` does to `character` (08): it learns
// the spell if it has the skill of the spell's school (the school by the
// spell's number, `guilds.spellsPerSchool` a school in the order of
// `guilds.schools`, whose names are skill keys); one that knows it, or
// lacks the skill, learns nothing.
enum class Reading : std::uint8_t { Learned, Known, NoSkill };
Reading readBook(Character& character, const CharacterRules& rules, const GuildRules& guilds, int spell);

// What the book of `spell` is to `character`, without reading it (the
// user's design, shown on a guild's spell card): the spell known; to be
// learnt now (the school's skill had); once the skill is learnt (the class
// may have it); never (the class may not).
enum class BookStanding : std::uint8_t { Known, Learnable, NeedsSkill, Never };
[[nodiscard]] BookStanding bookStanding(const Character& character, const CharacterRules& rules,
                                        const GuildRules& guilds, int spell);

// Who may use an item that asks something of its user (the user's design,
// shown on its card): one of a skill (a weapon, a shield, armour of its
// skill group) to one who has the skill now, or once it is learnt (the class
// may have it); a spellbook as its bookStanding, Learnable now, NeedsSkill
// once learnt. Each of `characters` in turn; nullopt for an item that asks
// nothing (worn by any, as a crown or boots, or not used on one, as a
// berry, a potion or what a quest asks for).
enum class UserOfItem : std::uint8_t { Now, OnceLearnt, Never };
[[nodiscard]] std::optional<std::vector<UserOfItem>> itemUses(const data::Item& item,
                                                              std::span<const Character> characters,
                                                              const CharacterRules& rules,
                                                              const GuildRules& guilds);

} // namespace mm6r::rules
