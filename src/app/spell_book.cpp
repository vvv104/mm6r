#include "mm6r/app/spell_book.h"

#include <nlohmann/json.hpp>

#include <format>

namespace mm6r::app {

namespace {

std::optional<Vec2> pointOf(const nlohmann::json& value) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number()) {
        return std::nullopt;
    }
    return Vec2(value[0].get<float>(), value[1].get<float>());
}

} // namespace

std::string SpellBookLayout::picture(std::size_t school, std::size_t spell) const {
    return school < prefixes.size() ? std::format("{}{:03}", prefixes[school], spell) : std::string();
}

Vec2 SpellBookLayout::tab(std::size_t school, bool open) const noexcept {
    return {open ? tabX : tabOtherX, tabY + (tabStep * static_cast<float>(school))};
}

core::Result<SpellBookLayout> parseSpellBookLayout(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return core::makeError("a JSON object is required", std::string(source));
    }
    SpellBookLayout out;
    for (const auto& [name, field] :
         {std::pair{"book", &out.book}, std::pair{"emblem", &out.emblem},
          std::pair{"slotSize", &out.slotSize}, std::pair{"spellTab", &out.spellTab},
          std::pair{"attackTab", &out.attackTab}}) {
        const auto value = root.find(name);
        const auto point = value != root.end() ? pointOf(*value) : std::nullopt;
        if (!point) {
            return core::makeError("two numbers are required", std::format("{}: {}", source, name));
        }
        *field = *point;
    }
    const auto tabs = root.find("tabs");
    if (tabs == root.end() || !tabs->is_object()) {
        return core::makeError("an object is required", std::format("{}: tabs", source));
    }
    for (const auto& [name, field] :
         {std::pair{"x", &out.tabX}, std::pair{"xOther", &out.tabOtherX}, std::pair{"y", &out.tabY},
          std::pair{"step", &out.tabStep}, std::pair{"buttonX", &out.tabButtonX}}) {
        const auto value = tabs->find(name);
        if (value == tabs->end() || !value->is_number()) {
            return core::makeError("a number is required", std::format("{}: tabs.{}", source, name));
        }
        *field = value->get<float>();
    }
    const auto tabSize = tabs->find("size");
    const auto size = tabSize != tabs->end() ? pointOf(*tabSize) : std::nullopt;
    if (!size) {
        return core::makeError("two numbers are required", std::format("{}: tabs.size", source));
    }
    out.tabSize = *size;
    const auto nameWidth = root.find("nameWidth");
    const auto lineLess = root.find("nameLineLess");
    if (nameWidth == root.end() || !nameWidth->is_number() || lineLess == root.end() ||
        !lineLess->is_array() || lineLess->size() != SpellBookLayout::kSpells) {
        return core::makeError("nameWidth and nameLineLess for each spell are required", std::string(source));
    }
    out.nameWidth = nameWidth->get<float>();
    for (std::size_t spell = 0; spell < SpellBookLayout::kSpells; ++spell) {
        if (!(*lineLess)[spell].is_number()) {
            return core::makeError("a number is required", std::format("{}: nameLineLess {}", source, spell));
        }
        out.nameLineLess.at(spell) = (*lineLess)[spell].get<float>();
    }
    const auto names = root.find("names");
    const auto schoolNames = root.find("schoolNames");
    if (schoolNames == root.end() || !schoolNames->is_array()) {
        return core::makeError("schoolNames are required", std::string(source));
    }
    for (const auto& line : *schoolNames) {
        if (!line.is_number_unsigned()) {
            return core::makeError("a line of GLOBAL.TXT is required",
                                   std::format("{}: schoolNames", source));
        }
        out.schoolNames.push_back(line.get<std::size_t>());
    }
    const auto prefixes = root.find("prefixes");
    const auto texts = root.find("schoolTexts");
    const auto slots = root.find("slots");
    if (prefixes == root.end() || !prefixes->is_array() || texts == root.end() || !texts->is_array() ||
        slots == root.end() || !slots->is_array() || names == root.end() || !names->is_array() ||
        prefixes->size() != texts->size() || prefixes->size() != slots->size() ||
        prefixes->size() != names->size() || prefixes->size() != schoolNames->size()) {
        return core::makeError("prefixes, schoolTexts, slots and names, one for each school, are required",
                               std::string(source));
    }
    for (std::size_t school = 0; school < slots->size(); ++school) {
        const auto& prefix = (*prefixes)[school];
        const auto& text = (*texts)[school];
        const auto& row = (*slots)[school];
        const auto& nameRow = (*names)[school];
        if (!prefix.is_string() || !text.is_number_unsigned() || !row.is_array() ||
            row.size() != SpellBookLayout::kSpells || !nameRow.is_array() ||
            nameRow.size() != SpellBookLayout::kSpells) {
            return core::makeError("a prefix, a text and a slot for each spell are required",
                                   std::format("{}: school {}", source, school));
        }
        std::array<Vec2, SpellBookLayout::kSpells> places{};
        for (std::size_t spell = 0; spell < places.size(); ++spell) {
            const auto point = pointOf(row[spell]);
            if (!point) {
                return core::makeError("two numbers are required",
                                       std::format("{}: slots {} {}", source, school, spell));
            }
            places.at(spell) = *point;
        }
        std::array<Vec2, SpellBookLayout::kSpells> nameAt{};
        for (std::size_t spell = 0; spell < nameAt.size(); ++spell) {
            const auto point = pointOf(nameRow[spell]);
            if (!point) {
                return core::makeError("two numbers are required",
                                       std::format("{}: names {} {}", source, school, spell));
            }
            nameAt.at(spell) = *point;
        }
        out.names.push_back(nameAt);
        out.prefixes.push_back(prefix.get<std::string>());
        out.schoolTexts.push_back(text.get<std::size_t>());
        out.slots.push_back(places);
    }
    return out;
}

} // namespace mm6r::app
