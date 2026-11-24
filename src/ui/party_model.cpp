#include "mm6r/ui/party_model.h"

#include "mm6r/game/party.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/party_creation.h"

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::ui {

namespace {

float share(int current, int full) {
    return full > 0 ? std::clamp(static_cast<float>(current) / static_cast<float>(full), 0.0f, 1.0f) : 0.0f;
}

} // namespace

Bindings partyBindings(const rules::CharacterRules& rules, const data::ItemTable& items,
                       const game::Party& party, const rules::PartyCreationRules& creation,
                       std::size_t selected) {
    auto values = std::make_shared<std::map<std::string, std::string, std::less<>>>();
    auto& v = *values;
    v["party.food"] = std::format("{}", party.food);
    v["party.gold"] = std::format("{}", party.gold);
    v["party.alarm"] = "none"; // no monsters yet (M8)
    for (std::size_t i = 0; i < party.characters.size(); ++i) {
        const auto& c = party.characters[i];
        const auto at = std::format("party.{}", i);
        if (c.name.empty()) {
            continue;
        }
        v[at + ".present"] = "1";
        const auto face = static_cast<std::size_t>(c.face);
        v[at + ".face"] = face < creation.faces.size() ? creation.faces[face] + "01" : std::string();
        const auto effects = rules::collectEffects(rules, items, c);
        const auto hp = share(c.hitPoints, effects.fullHitPoints);
        v[at + ".hp"] = std::format("{}", hp);
        constexpr float kHalf = 0.5f;
        constexpr float kQuarter = 0.25f;
        std::string state = "low";
        if (hp > kHalf) {
            state = "high";
        } else if (hp > kQuarter) {
            state = "half";
        }
        v[at + ".hp.state"] = state;
        v[at + ".sp"] = std::format("{}", share(c.spellPoints, effects.fullSpellPoints));
        v[at + ".selected"] = i == selected ? "1" : "";
        const bool recovering = false; // no recovery before combat (M8)
        v[at + ".recovering"] = recovering ? "1" : "";
        v[at + ".idle"] = i != selected && !recovering ? "1" : "";
    }
    return [values = std::move(values)](std::string_view path) -> std::optional<std::string> {
        const auto found = values->find(path);
        return found == values->end() ? std::nullopt : std::optional<std::string>(found->second);
    };
}

} // namespace mm6r::ui
