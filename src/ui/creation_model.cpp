#include "mm6r/ui/creation_model.h"

#include "mm6r/data/numbered_text.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/party_creation.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>

namespace mm6r::ui {

namespace {

constexpr std::array<std::string_view, rules::kStatistics> kStatisticKeys = {
    "might", "intellect", "personality", "endurance", "accuracy", "speed", "luck"};
constexpr int kNone = 153;
constexpr std::size_t kTiers = 3;
// The moving parts (read from the exe): the sky goes right a pixel a frame,
// its second picture a screen behind it; the fires have 29 pictures, the
// arrows 19, shown from the last back.
constexpr std::size_t kScreen = 640;
constexpr std::size_t kSkyY = 2;
constexpr std::size_t kFires = 29;
constexpr std::size_t kArrows = 19;
// The arrows of a statistic: 158 from a character to the next, 16 from a
// statistic to the next, the left one 9 in, the right one 138.
constexpr std::size_t kStatTop = 162;
constexpr std::size_t kStatStep = 16;
constexpr std::size_t kColumn = 158;
constexpr std::size_t kArrowLeft = 9;
constexpr std::size_t kArrowRight = 138;

std::string upper(std::string text) {
    std::ranges::transform(text, text.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

struct Model {
    std::map<std::string, std::string, std::less<>> values;
    const data::NumberedText* global = nullptr;

    std::optional<std::string> operator()(std::string_view path) const {
        for (const std::string_view prefix : {"global.", "upper."}) {
            if (!path.starts_with(prefix)) {
                continue;
            }
            std::size_t number = 0;
            const auto digits = path.substr(prefix.size());
            const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), number);
            if (error == std::errc() && end == digits.data() + digits.size()) {
                std::string text(global->at(number));
                return prefix == "upper." ? upper(std::move(text)) : text;
            }
            return std::nullopt;
        }
        const auto found = values.find(path);
        return found == values.end() ? std::nullopt : std::optional<std::string>(found->second);
    }
};

} // namespace

Bindings creationBindings(const rules::PartyCreation& party, const rules::CharacterRules& rules,
                          const rules::PartyCreationRules& creation, const data::NumberedText& global,
                          const std::vector<std::string>& classNames, CreationSelection selection,
                          const CreationMotion& motion) {
    auto model = std::make_shared<Model>();
    model->global = &global;
    auto& v = model->values;
    const auto skillName = [&](std::size_t skill) {
        return skill < rules.skills.size()
                   ? std::string(global.at(static_cast<std::size_t>(rules.skills[skill].nameText)))
                   : std::string();
    };
    const auto className = [&](std::size_t line) {
        const auto row = line * kTiers;
        return row < classNames.size() ? classNames[row] : std::string();
    };
    for (std::size_t i = 0; i < party.characters().size(); ++i) {
        const auto& c = party.characters()[i];
        const auto at = std::format("creation.{}", i);
        const auto face = static_cast<std::size_t>(c.face);
        v[at + ".face"] = face < creation.faces.size() ? "cc" + creation.faces[face] : std::string();
        v[at + ".frame"] = selection.character == i ? motion.selection : std::string();
        v[at + ".classIcon"] =
            c.classLine < creation.classIcons.size() ? creation.classIcons[c.classLine] : "";
        v[at + ".class"] = className(c.classLine);
        v[at + ".name"] = c.name;
        const auto& start = rules.classes.at(c.classLine).startStatistics;
        for (std::size_t s = 0; s < rules::kStatistics; ++s) {
            const auto stat = std::format("{}.stat.{}", at, kStatisticKeys[s]);
            v[stat] = std::format("{}", c.statistics[s]);
            if (c.statistics[s] < start[s]) {
                v[stat + ".state"] = "below";
            } else {
                const bool above = c.statistics[s] > start[s] || c.statistics[s] == creation.maximum;
                v[stat + ".state"] = above ? "above" : "";
            }
        }
        std::size_t j = 0;
        for (const auto skill : party.startSkills(i)) {
            v[std::format("{}.skill.{}", at, j++)] = skillName(skill);
        }
        for (const auto pick : c.picks) {
            const auto line = std::format("{}.skill.{}", at, j++);
            v[line] = pick >= 0 ? skillName(static_cast<std::size_t>(pick)) : std::string(global.at(kNone));
            v[line + ".state"] = pick >= 0 ? "picked" : "none";
        }
    }
    const auto selectedLine = party.characters().at(selection.character).classLine;
    for (std::size_t n = 0; n < rules.classes.size(); ++n) {
        v[std::format("creation.class.{}", n)] = className(n);
        v[std::format("creation.class.{}.state", n)] = n == selectedLine ? "selected" : "";
    }
    const auto offered = party.offeredSkills(selection.character);
    for (std::size_t n = 0; n < offered.size(); ++n) {
        const auto name = skillName(offered[n]);
        const auto& picks = party.characters().at(selection.character).picks;
        const auto at = std::format("creation.offered.{}", n);
        v[at] = name.substr(0, name.find(' '));
        v[at + ".state"] =
            std::ranges::find(picks, static_cast<int>(offered[n])) != picks.end() ? "picked" : "";
    }
    v["creation.pool"] = std::format("{}", party.pool());
    v["creation.ready"] = party.ready() ? "1" : "";
    const auto sky = motion.frame % (kScreen + 1);
    v["creation.sky.0"] = std::format("{},{}", sky, kSkyY);
    v["creation.sky.1"] = std::format("{},{}", static_cast<int>(sky) - static_cast<int>(kScreen), kSkyY);
    const auto fire = (motion.frame % kFires) + 1;
    v["creation.fire.left"] = std::format("fl{}", fire);
    v["creation.fire.right"] = std::format("fr{}", fire);
    const auto arrow = ((kArrows - (motion.frame % kArrows)) % kArrows) + 1;
    const auto statY = kStatTop + (kStatStep * selection.statistic);
    for (const auto& [side, letter, x] :
         {std::tuple{"left", 'l', kArrowLeft}, std::tuple{"right", 'r', kArrowRight}}) {
        const auto at = std::format("creation.arrow.{}", side);
        v[at] = std::format("arrow{}{}", letter, arrow);
        v[at + ".at"] = std::format("{},{}", x + (kColumn * selection.character), statY);
    }
    for (const std::string_view button : {"lower", "raise", "ok"}) {
        v[std::format("creation.pressed.{}", button)] = motion.pressed == button ? "1" : "";
    }
    return [model = std::move(model)](std::string_view path) { return (*model)(path); };
}

} // namespace mm6r::ui
