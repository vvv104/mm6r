#include "mm6r/ui/character_card.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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
// Day, Days, Hour, Hours, Minute, Minutes, Second, Seconds.
constexpr std::array<std::pair<std::size_t, std::size_t>, 4> kUnitTexts = {
    {{56, 57}, {109, 110}, {437, 436}, {439, 438}}};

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

std::string timeLeft(std::int64_t seconds, const Bindings& texts) {
    constexpr std::int64_t kMinute = 60;
    constexpr std::int64_t kHour = 60 * kMinute;
    constexpr std::int64_t kDay = 24 * kHour;
    seconds = std::max<std::int64_t>(seconds, 0);
    const std::int64_t days = seconds / kDay;
    const std::int64_t hours = seconds % kDay / kHour;
    const std::int64_t minutes = seconds % kHour / kMinute;
    const std::int64_t rest = seconds % kMinute;
    std::string out;
    const auto piece = [&](std::int64_t count, std::size_t unit) {
        const auto [one, many] = kUnitTexts.at(unit);
        const auto word = texts(std::format("global.{}", count == 1 ? one : many)).value_or(std::string());
        out += std::format("{}{} {}", out.empty() ? "" : " ", count, word);
    };
    if (days > 0) {
        piece(days, 0);
    }
    if (hours > 0) {
        piece(hours, 1);
    }
    if (days == 0) {
        piece(minutes, 2);
    }
    if (hours == 0) {
        piece(rest, 3);
    }
    return out;
}

CharacterCard characterCard(const Bindings& character, std::string_view severity, std::string face,
                            std::vector<CharacterCard::Spell> spells) {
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
    // "None" in the pattern with no spells in effect, nothing with them (the exe's).
    auto pattern = global(kActiveSpellsText);
    if (const auto at = pattern.find("%s"); at != std::string::npos) {
        pattern.replace(at, 2, spells.empty() ? global(kNoneText) : std::string());
    }
    card.activeSpells = std::move(pattern);
    card.spells = std::move(spells);
    return card;
}

} // namespace mm6r::ui
