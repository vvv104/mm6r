#include "mm6r/ui/spell_text.h"

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::ui {

data::Spell withOwnTexts(data::Spell spell, const Strings& strings) {
    const std::array<std::pair<std::string_view, std::string*>, 4> fields{
        {{"description", &spell.description},
         {"normal", &spell.byMastery[0]},
         {"expert", &spell.byMastery[1]},
         {"master", &spell.byMastery[2]}}};
    for (const auto& [field, text] : fields) {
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
