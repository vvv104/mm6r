#include "mm6r/ui/spell_text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::ui {

namespace {

// The text (Windows-1252) with straight quotes and no space too many.
std::string tidied(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    std::size_t spaces = 0;
    for (const char c : text) {
        if (c == ' ') {
            ++spaces;
            continue;
        }
        if (spaces > 0 && !out.empty() && c != '.' && c != ',') {
            const char last = out.back();
            const bool sentence = last == '.' || last == '!' || last == '?';
            out.append(std::min<std::size_t>(spaces, sentence ? 2 : 1), ' ');
        }
        spaces = 0;
        switch (static_cast<unsigned char>(c)) {
        case 0x91:
        case 0x92:
            out.push_back('\'');
            break;
        case 0x93:
        case 0x94:
            out.push_back('"');
            break;
        default:
            out.push_back(c);
        }
    }
    return out;
}

} // namespace

data::Spell withOwnTexts(data::Spell spell, const Strings& strings) {
    const std::array<std::pair<std::string_view, std::string*>, 4> fields{
        {{"description", &spell.description},
         {"normal", spell.byMastery.data()},
         {"expert", &spell.byMastery[1]},
         {"master", &spell.byMastery[2]}}};
    for (const auto& [field, text] : fields) {
        *text = tidied(*text);
        const auto key = std::format("spells.{}.{}", spell.number, field);
        if (strings.has(key)) {
            *text = strings.get(key);
            continue;
        }
        const auto from = key + ".from";
        const auto to = key + ".to";
        if (!strings.has(from) || !strings.has(to)) {
            continue;
        }
        const auto part = strings.get(from);
        if (const auto at = text->find(part); at != std::string::npos) {
            text->replace(at, part.size(), strings.get(to));
        }
    }
    return spell;
}

} // namespace mm6r::ui
