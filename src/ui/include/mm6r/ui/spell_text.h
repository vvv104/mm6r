#pragma once

#include "mm6r/data/spell_table.h"
#include "mm6r/ui/strings.h"

namespace mm6r::ui {

// `spell` of the player's Spells.txt as its card shows it: its quotes and
// apostrophes straight, no space too many (two at most after a sentence), and
// the texts of those that work otherwise here (docs/en/deviations.md) or are
// misspelt as `strings` gives them:
// "spells.<number>.<field>", the field one of description, normal, expert and
// master, the whole text; or its "from" and "to", the part of the text
// replaced. A text without the part (data in another language) stays.
[[nodiscard]] data::Spell withOwnTexts(data::Spell spell, const Strings& strings);

} // namespace mm6r::ui
