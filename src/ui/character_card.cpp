#include "mm6r/ui/character_card.h"

#include <cstddef>
#include <format>
#include <utility>

namespace mm6r::ui {

namespace {

// GLOBAL.TXT (read from the exe): Condition, None, Hit Points, Quick Spell,
// Spell Points, "Active Spells: %s".
constexpr std::size_t kConditionText = 47;
constexpr std::size_t kNoneText = 153;
constexpr std::size_t kHitPointsText = 108;
constexpr std::size_t kQuickSpellText = 172;
constexpr std::size_t kSpellPointsText = 212;
constexpr std::size_t kActiveSpellsText = 450;

} // namespace

u32 cardInk(std::string_view colour) noexcept {
    if (colour == "higher" || colour == "mild") {
        return 0x00FF00FF;
    }
    if (colour == "lower") {
        return 0xFFFF64FF;
    }
    if (colour == "low") {
        return 0xFF0000FF;
    }
    if (colour == "serious") {
        return 0xE1CD23FF;
    }
    if (colour == "grave") {
        return 0xFF2300FF;
    }
    return 0xFFFFFFFF;
}

CharacterCard characterCard(const Bindings& character, std::string_view severity, std::string face) {
    const auto value = [&](std::string_view path) { return character(path).value_or(std::string()); };
    const auto global = [&](std::size_t number) { return value(std::format("global.{}", number)); };
    CharacterCard card;
    card.face = std::move(face);
    card.title = value("title");
    // "Hit Points : 20 / 25": only the current points coloured (the exe's).
    for (const auto& [text, key] : {std::pair{kHitPointsText, "hp"}, std::pair{kSpellPointsText, "sp"}}) {
        auto state = value(std::format("{}.state", key));
        if (state == "same") {
            state.clear();
        }
        card.lines.push_back(
            {{.text = std::format("{} : ", global(text)), .colour = {}},
             {.text = value(std::format("{}.now", key)), .colour = std::move(state)},
             {.text = std::format(" / {}", value(std::format("{}.base", key))), .colour = {}}});
    }
    card.lines.push_back({{.text = std::format("{}: ", global(kConditionText)), .colour = {}},
                          {.text = value("condition"), .colour = std::string(severity)}});
    card.lines.push_back(
        {{.text = std::format("{}: {}", global(kQuickSpellText), value("quickSpell")), .colour = {}}});
    // No spells in effect yet: "None" in the pattern (the exe's).
    auto pattern = global(kActiveSpellsText);
    if (const auto at = pattern.find("%s"); at != std::string::npos) {
        pattern.replace(at, 2, global(kNoneText));
    }
    card.activeSpells = std::move(pattern);
    return card;
}

} // namespace mm6r::ui
