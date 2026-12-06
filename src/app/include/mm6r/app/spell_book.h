#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::app {

// How the spellbook lies on the exe's 640 x 480 screen (ui/spell_book.json,
// read from the exe; 06): the book and its page mask (pagemask), the
// school's picture (<prefix>000), each spell of each school (<prefix>%03d)
// with its button, the tabs of the schools, the button of the quick spell
// (TABSPELL), the boxes of the spells' names, and the lines of GLOBAL.TXT the tabs' hints are.
struct SpellBookLayout {
    static constexpr std::size_t kSpells = 11; // a school's

    Vec2 book{0.0f};
    Vec2 emblem{0.0f};
    std::vector<std::array<Vec2, kSpells>> slots; // by school, by spell
    Vec2 slotSize{0.0f};
    float tabX = 0.0f;      // the open school's tab
    float tabOtherX = 0.0f; // the others'
    float tabY = 0.0f;
    float tabStep = 0.0f;
    float tabButtonX = 0.0f; // the tabs' buttons
    Vec2 tabSize{0.0f};
    Vec2 spellTab{0.0f};
    // The button of the attack spell (the user's choice after GrayFace's
    // patch: its picture GF-ASpell where the patch is installed, else
    // TABSPELL), its place ours until GrayFace's is measured.
    Vec2 attackTab{0.0f};
    // The names of the spells: each centred in a box `nameWidth` wide from
    // its place (by school, by spell), its lines `nameLineLess[spell]`
    // pixels nearer than the font's height.
    std::vector<std::array<Vec2, kSpells>> names;
    float nameWidth = 0.0f;
    std::array<float, kSpells> nameLineLess{};
    std::vector<std::string> prefixes;    // by school
    std::vector<std::size_t> schoolTexts; // by school
    std::vector<std::size_t> schoolNames; // by school: GLOBAL.TXT's line of its name

    // The picture of spell `spell` (1 to 11; 0 the school's) of `school`.
    [[nodiscard]] std::string picture(std::size_t school, std::size_t spell) const;
    // The top left of the tab of `school`, open or not.
    [[nodiscard]] Vec2 tab(std::size_t school, bool open) const noexcept;
};

// The layout of a JSON object as ui/spell_book.json holds it; every school
// with a slot for each of its spells, a prefix and a text.
[[nodiscard]] core::Result<SpellBookLayout> parseSpellBookLayout(std::string_view json,
                                                                 std::string_view source);

} // namespace mm6r::app
