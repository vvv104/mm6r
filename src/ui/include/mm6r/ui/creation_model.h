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

// What moves on the screen (read from the exe): its frame, the picture of
// the frame round the selected character's face, the button shown pressed.
struct CreationMotion {
    std::size_t frame = 0;
    std::string selection;
    std::string pressed; // "lower", "raise", "ok" or none
};

// The bindings of the party creation screen (06, 08, read from the exe):
//   global.<n>, upper.<n>               the text n of GLOBAL.TXT, as it is and in capitals
//   creation.<i>.face, .classIcon       the icons of character i's face and class
//   creation.<i>.frame                  the frame round the face of the selected one
//   creation.<i>.class, .name
//   creation.<i>.stat.<key>, .stat.<key>.state   its value; "below" its start, "above" it or at the most
//   creation.<i>.skill.<j>, .state      its skills: the class's, then the picks ("picked", "none" while free)
//   creation.class.<n>, .state          the classes; "selected" the selected character's
//   creation.offered.<n>, .state        the skills offered to the selected character's class, their
//                                       first word; "picked" those they picked
//   creation.pool, creation.ready       the points left; "1" once the party can start
//   creation.sky.0, .1                  where the sky's two pictures are
//   creation.fire.left, .right          the pictures of the fires at the sides
//   creation.arrow.left, .right, .at    the arrows at the selected statistic and where they are
//   creation.pressed.<button>           "1" on the one pressed
[[nodiscard]] Bindings creationBindings(const rules::PartyCreation& party, const rules::CharacterRules& rules,
                                        const rules::PartyCreationRules& creation,
                                        const data::NumberedText& global,
                                        const std::vector<std::string>& classNames,
                                        CreationSelection selection, const CreationMotion& motion = {});

} // namespace mm6r::ui
