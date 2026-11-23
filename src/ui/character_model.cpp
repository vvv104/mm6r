#include "mm6r/ui/character_model.h"

#include "mm6r/data/numbered_text.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"

#include <array>
#include <charconv>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace mm6r::ui {

namespace {

constexpr std::array<std::string_view, rules::kStatistics> kStatisticKeys = {
    "might", "intellect", "personality", "endurance", "accuracy", "speed", "luck"};

std::string state(int now, int base, int lowPercent) {
    if (now > base) {
        return "higher";
    }
    if (now == base) {
        return "same";
    }
    return (now * 100) < (base * lowPercent) ? "low" : "lower";
}

std::string signedNumber(int value) {
    return value >= 0 ? std::format("+{}", value) : std::format("{}", value);
}

std::string range(const rules::DamageRange& damage) {
    return damage.minimum == damage.maximum ? std::format("{}", damage.minimum)
                                            : std::format("{} - {}", damage.minimum, damage.maximum);
}

// `format` with each %s replaced by the next of `values`.
std::string fill(std::string_view format, std::initializer_list<std::string_view> values) {
    std::string out;
    const auto* next = values.begin();
    for (std::size_t i = 0; i < format.size(); ++i) {
        if (format[i] == '%' && i + 1 < format.size() && format[i + 1] == 's') {
            if (next != values.end()) {
                out += *next++;
            }
            ++i;
            continue;
        }
        out += format[i];
    }
    return out;
}

// A value as now and at base under `name`.
void putPair(std::map<std::string, std::string, std::less<>>& values, const std::string& name, int now,
             int base, int lowPercent) {
    values[name + ".now"] = std::format("{}", now);
    values[name + ".base"] = std::format("{}", base);
    values[name + ".state"] = state(now, base, lowPercent);
}

// Every binding of the window but global.<n>, which is read as asked.
struct Model {
    std::map<std::string, std::string, std::less<>> values;
    const data::NumberedText* global = nullptr;

    std::optional<std::string> operator()(std::string_view path) const {
        constexpr std::string_view kGlobal = "global.";
        if (path.starts_with(kGlobal) && global != nullptr) {
            std::size_t number = 0;
            const auto digits = path.substr(kGlobal.size());
            const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
            if (error == std::errc() && end == digits.data() + digits.size()) {
                return std::string(global->at(number));
            }
            return std::nullopt;
        }
        const auto found = values.find(path);
        return found == values.end() ? std::nullopt : std::optional<std::string>(found->second);
    }
};

} // namespace

Bindings characterBindings(const rules::CharacterRules& rules, const data::ItemTable& items,
                           const rules::Character& character, int year, const CharacterTexts& texts,
                           int lowPercent) {
    const auto effects = rules::collectEffects(rules, items, character);
    auto model = std::make_shared<Model>();
    model->global = texts.global;
    auto& v = model->values;
    const auto global = [&](int number) {
        return texts.global != nullptr ? std::string(texts.global->at(static_cast<std::size_t>(number))) : "";
    };
    constexpr std::size_t kTiers = 3;
    const auto classRow = (character.classLine * kTiers) + static_cast<std::size_t>(character.tier);
    const auto className = classRow < texts.classNames.size() ? texts.classNames[classRow] : std::string();
    constexpr int kTitle = 429;
    constexpr int kNone = 153;
    v["name"] = character.name;
    v["class"] = className;
    v["title"] = fill(global(kTitle), {character.name, className});
    v["skillPoints"] = std::format("{}", character.skillPoints);
    v["experience"] = std::format("{}", character.experience);
    for (std::size_t s = 0; s < rules::kStatistics; ++s) {
        putPair(v, std::format("stat.{}", kStatisticKeys[s]), effects.statistics[s],
                effects.baseStatistics[s], lowPercent);
    }
    putPair(v, "hp", character.hitPoints, effects.fullHitPoints, lowPercent);
    putPair(v, "sp", character.spellPoints, effects.fullSpellPoints, lowPercent);
    putPair(v, "ac", effects.armorClass, effects.baseArmorClass, lowPercent);
    putPair(v, "level", effects.level, effects.baseLevel, lowPercent);
    putPair(v, "age", rules::age(character, year), rules::baseAge(character, year), lowPercent);
    for (std::size_t r = 0; r < effects.resistances.size(); ++r) {
        putPair(v, std::format("resist.{}", r), effects.resistances[r], effects.baseResistances[r],
                lowPercent);
    }
    if (effects.condition && *effects.condition < rules.conditions.size()) {
        v["condition"] = global(rules.conditions[*effects.condition].nameText);
        v["condition.state"] = "bad";
    } else {
        v["condition"] = global(rules.goodConditionText);
        v["condition.state"] = "good";
    }
    v["quickSpell"] = global(kNone);
    v["attack"] = signedNumber(effects.attack);
    v["damage"] = range(effects.damage);
    v["shoot"] = signedNumber(effects.shoot);
    if (effects.shootDamage) {
        v["shootDamage"] = range(*effects.shootDamage);
    } else if (texts.strings != nullptr) {
        v["shootDamage"] = texts.strings->get("character.notAvailable");
    }
    return [model = std::move(model)](std::string_view path) { return (*model)(path); };
}

} // namespace mm6r::ui
