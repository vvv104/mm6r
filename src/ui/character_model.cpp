#include "mm6r/ui/character_model.h"

#include "mm6r/data/item_table.h"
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

// The skill (by index of rules.skills) of the weapon in the main hand, if any.
std::optional<std::size_t> skillInHand(const rules::CharacterRules& rules, const data::ItemTable& items,
                                       const rules::Character& character) {
    const auto* worn = character.equipped(rules::EquipmentSlot::MainHand);
    const auto* kind = worn != nullptr ? items.find(worn->number) : nullptr;
    if (kind == nullptr) {
        return std::nullopt;
    }
    std::string key;
    for (const char c : kind->skillGroup) {
        key += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    const auto index = rules.skillIndex(key);
    return index < 0 ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(index));
}

// skills.<weapons|armor|magic|misc>: count, none, and for each skill known
// .<i>.name, .mastery (Expert or Master, else empty), .level, .state (used
// for the skill of the weapon in hand), .skill (its index of rules.skills).
template <typename Global>
void putSkills(std::map<std::string, std::string, std::less<>>& v, const rules::CharacterRules& rules,
               const data::ItemTable& items, const rules::Character& character, const Global& global) {
    using Category = rules::SkillDef::Category;
    constexpr std::array<std::pair<Category, std::string_view>, 4> kCategories = {{
        {Category::Weapon, "weapons"},
        {Category::Armor, "armor"},
        {Category::Magic, "magic"},
        {Category::Misc, "misc"},
    }};
    constexpr int kExpert = 433;
    constexpr int kMaster = 432;
    const auto inHand = skillInHand(rules, items, character);
    for (const auto& [category, name] : kCategories) {
        std::size_t count = 0;
        for (std::size_t s = 0; s < rules.skills.size() && s < character.skills.size(); ++s) {
            const auto& known = character.skills[s];
            if (rules.skills[s].category != category || known.mastery == rules::Mastery::None) {
                continue;
            }
            const auto at = std::format("skills.{}.{}", name, count);
            v[at + ".name"] = global(rules.skills[s].nameText);
            std::string mastery;
            if (known.mastery == rules::Mastery::Expert) {
                mastery = global(kExpert);
            } else if (known.mastery == rules::Mastery::Master) {
                mastery = global(kMaster);
            }
            v[at + ".mastery"] = mastery;
            v[at + ".level"] = std::format("{}", known.level);
            v[at + ".state"] = inHand == s ? "used" : "";
            v[at + ".skill"] = std::format("{}", s);
            ++count;
        }
        v[std::format("skills.{}.count", name)] = std::format("{}", count);
        v[std::format("skills.{}.none", name)] = count == 0 ? "1" : "";
    }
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
    const auto effects = rules::collectEffects(rules, items, character, year);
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
    putSkills(v, rules, items, character, global);
    int listed = 0;
    for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
        const auto index = character.inventory[cell];
        if (index <= 0 || static_cast<std::size_t>(index) > character.items.size()) {
            continue;
        }
        if (const auto* kind = items.find(character.items[static_cast<std::size_t>(index) - 1].number)) {
            const auto& item = character.items[static_cast<std::size_t>(index) - 1];
            v[std::format("inventory.{}.icon", listed)] = kind->picture;
            v[std::format("inventory.{}.cell", listed)] = std::format("{}", cell);
            // Broken red over not identified green, as the original shows them.
            std::string state;
            if ((item.flags & rules::kBroken) != 0) {
                state = "broken";
            } else if ((item.flags & rules::kIdentified) == 0) {
                state = "unidentified";
            }
            v[std::format("inventory.{}.state", listed)] = state;
            ++listed;
        }
    }
    v["inventory.count"] = std::format("{}", listed);
    const auto face = static_cast<std::size_t>(character.face);
    v["doll.body"] = face < texts.bodies.size() ? texts.bodies[face] : std::string();
    // The free arm: <body>arm1 for <body>bod, where the original puts it.
    constexpr std::string_view kBody = "bod";
    if (face < texts.bodies.size() && face < texts.bareArms.size() && texts.bodies[face].ends_with(kBody)) {
        if (const auto& at = texts.bareArms[face]; at.has_value()) {
            const auto& body = texts.bodies[face];
            v["doll.arm"] = body.substr(0, body.size() - kBody.size()) + "arm1";
            v["doll.arm.at"] = std::format("{},{}", at->at(0), at->at(1));
        }
    }
    for (std::size_t slot = 0; slot < rules::kEquipmentSlots; ++slot) {
        const auto* worn = character.equipped(static_cast<rules::EquipmentSlot>(slot));
        const auto* kind = worn != nullptr ? items.find(worn->number) : nullptr;
        if (kind != nullptr && (kind->equipX != 0 || kind->equipY != 0)) {
            v[std::format("doll.{}.icon", slot)] = kind->picture;
            v[std::format("doll.{}.at", slot)] = std::format("{},{}", kind->equipX, kind->equipY);
        }
    }
    // The awards it has, in the order of their bits (measured: four guilds).
    std::size_t awarded = 0;
    if (texts.awards != nullptr) {
        for (std::size_t bit = 0; bit < texts.awards->size(); ++bit) {
            if (const auto text = texts.awards->at(bit); !text.empty() && character.hasAward(bit)) {
                v[std::format("awards.{}", awarded++)] = std::string(text);
            }
        }
    }
    v["awards.count"] = std::format("{}", awarded);
    return [model = std::move(model)](std::string_view path) { return (*model)(path); };
}

} // namespace mm6r::ui
