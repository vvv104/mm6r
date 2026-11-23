#pragma once

#include "mm6r/ui/layout.h"

#include <cstddef>
#include <string>
#include <vector>

namespace mm6r::data {
class NumberedText;
} // namespace mm6r::data

namespace mm6r::rules {
class PartyCreation;
struct CharacterRules;
struct PartyCreationRules;
} // namespace mm6r::rules

namespace mm6r::ui {

// What the creation screen points at: a statistic of a character, which
// + and - change and whose class and skills the bottom shows.
struct CreationSelection {
    std::size_t character = 0;
    std::size_t statistic = 0;
};

// The bindings of the party creation screen (06, 08):
//   global.<n>                          the text n of GLOBAL.TXT
//   creation.<i>.face, .classIcon       the icons of character i's face and class
//   creation.<i>.class, .name
//   creation.<i>.stat.<key>, .stat.<key>.state   its value; below its start: "below"
//   creation.<i>.selected.<k>           "1" on the statistic selected
//   creation.<i>.skill.<j>, .state      its skills: the class's, then the picks ("none" while free)
//   creation.class.<n>, .state          the classes; "selected" the selected character's
//   creation.offered.<n>                the skills offered to the selected character's class
//   creation.pool, creation.ready       the points left; "1" once the party can start
[[nodiscard]] Bindings creationBindings(const rules::PartyCreation& party, const rules::CharacterRules& rules,
                                        const rules::PartyCreationRules& creation,
                                        const data::NumberedText& global,
                                        const std::vector<std::string>& classNames,
                                        CreationSelection selection);

} // namespace mm6r::ui
