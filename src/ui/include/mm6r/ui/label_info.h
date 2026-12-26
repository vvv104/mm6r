#pragma once

#include "mm6r/ui/layout.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {
class NumberedText;
} // namespace mm6r::data

namespace mm6r::rules {
struct Character;
struct CharacterRules;
struct QuickReferenceRules;
} // namespace mm6r::rules

namespace mm6r::ui {

// What a right click held on a label of the character window tells (06), as
// the exe: a title, a body (its parts coloured by the marks of
// coloured_text.h) and, for a skill, the lines of its masteries.
struct LabelInfo {
    struct Row {
        std::string label; // Normal, Expert, Master
        std::string text;
        std::uint32_t ink = 0; // the colour of its text, 0xRRGGBBAA; 0: the card's
    };
    std::string title;
    std::string body;
    std::vector<Row> rows;
    bool colons = true; // a colon after each row's label (the exe's masteries)
};

// What the labels tell from: the player's data and the rules.
struct LabelInfoSource {
    const data::NumberedText* global = nullptr;                      // GLOBAL.TXT
    const std::vector<std::string>* stats = nullptr;                 // STATS.TXT, by row from 0
    const std::vector<std::string>* classNames = nullptr;            // Class.txt, by row from 0
    const std::vector<std::string>* classes = nullptr;               // its descriptions
    const std::vector<std::array<std::string, 4>>* skills = nullptr; // SKILLDES.TXT, by row from 0
    const rules::CharacterRules* rules = nullptr;
    const rules::QuickReferenceRules* colours = nullptr; // of the conditions
    std::int64_t trainingExperience = 0;                 // rules::TradeRules
    std::uint64_t now = 0;                               // the game's ticks, 256 a minute
};

// The info of `character`'s label whose button asks for `command`:
//   info.<title>.<row>         the title of GLOBAL.TXT, the body of STATS.TXT
//   info.condition             Condition, then each condition the character has,
//                              the worst first, coloured, with the days and hours since it began
//   info.experience            Experience, then what training to the next level wants
//   info.class                 the class's name and description (Class.txt)
//   info.skill.<category>.<n>  the n-th skill the page shows of a category
//                              (`bindings`: characterBindings), its description and masteries
// nullopt for another command, or when the data has nothing for it.
[[nodiscard]] std::optional<LabelInfo> labelInfo(std::string_view command, const rules::Character& character,
                                                 const Bindings& bindings, const LabelInfoSource& source);

// The info of what is pointed at on the creation screen (CreationScreen::inspected, read from the exe):
//   stat.<n>                  a statistic: its name and the body of STATS.TXT
//   class.<line>              the first tier of a class, as info.class
//   skill.<n>                 a skill of the rules, its description; with ".masteries" those too
[[nodiscard]] std::optional<LabelInfo> creationInfo(std::string_view what, const LabelInfoSource& source);

} // namespace mm6r::ui
