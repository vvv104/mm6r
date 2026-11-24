#include "mm6r/data/spell_table.h"

#include <algorithm>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kInSchoolColumn = 1;
constexpr std::size_t kNameColumn = 2;
constexpr std::size_t kResistanceColumn = 3;
constexpr std::size_t kShortNameColumn = 4;
constexpr std::size_t kFirstCostColumn = 5;
constexpr std::size_t kDescriptionColumn = 8;
constexpr std::size_t kFirstMasteryColumn = 9;

} // namespace

SpellTable SpellTable::parse(const TabTable& table) {
    SpellTable spells;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto number = cellNumber(table.cell(r, kNumberColumn));
        if (!number || *number <= 0) {
            continue;
        }
        Spell spell;
        spell.number = static_cast<std::uint32_t>(*number);
        spell.inSchool =
            static_cast<std::uint32_t>(std::max(0, cellNumber(table.cell(r, kInSchoolColumn)).value_or(0)));
        spell.name = std::string(table.cell(r, kNameColumn));
        spell.resistance = std::string(table.cell(r, kResistanceColumn));
        spell.shortName = std::string(table.cell(r, kShortNameColumn));
        for (std::size_t m = 0; m < spell.cost.size(); ++m) {
            spell.cost.at(m) = cellNumber(table.cell(r, kFirstCostColumn + m)).value_or(0);
            spell.byMastery.at(m) = std::string(table.cell(r, kFirstMasteryColumn + m));
        }
        spell.description = std::string(table.cell(r, kDescriptionColumn));
        spells.m_spells.push_back(std::move(spell));
    }
    return spells;
}

const Spell* SpellTable::find(std::uint32_t number) const {
    const auto found = std::ranges::find(m_spells, number, &Spell::number);
    return found == m_spells.end() ? nullptr : &*found;
}

} // namespace mm6r::data
