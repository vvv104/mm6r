#pragma once

#include "mm6r/data/spell_table.h"
#include "mm6r/ui/strings.h"

namespace mm6r::ui {

// `spell` of the player's Spells.txt with the texts of those that work
// otherwise here (docs/en/deviations.md) as `strings` gives them:
// "spells.<number>.<field>", the field one of description, normal, expert and
// master, the whole text; or its "from" and "to", the part of the text
// replaced. A text without the part (data in another language) stays.
[[nodiscard]] data::Spell withOwnTexts(data::Spell spell, const Strings& strings);

} // namespace mm6r::ui
