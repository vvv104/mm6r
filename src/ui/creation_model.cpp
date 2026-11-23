#include "mm6r/ui/creation_model.h"

#include "mm6r/data/numbered_text.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/party_creation.h"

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
constexpr int kNone = 153;
constexpr std::size_t kTiers = 3;

struct Model {
    std::map<std::string, std::string, std::less<>> values;
    const data::NumberedText* global = nullptr;

    std::optional<std::string> operator()(std::string_view path) const {
        constexpr std::string_view kGlobal = "global.";
        if (path.starts_with(kGlobal)) {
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

Bindings creationBindings(const rules::PartyCreation& party, const rules::CharacterRules& rules,
                          const rules::PartyCreationRules& creation, const data::NumberedText& global,
                          const std::vector<std::string>& classNames, CreationSelection selection) {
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
        v[at + ".face"] = face < creation.faces.size() ? creation.faces[face] + "01" : std::string();
        v[at + ".classIcon"] =
            c.classLine < creation.classIcons.size() ? creation.classIcons[c.classLine] : "";
        v[at + ".class"] = className(c.classLine);
        v[at + ".name"] = c.name;
        const auto& start = rules.classes.at(c.classLine).startStatistics;
        for (std::size_t s = 0; s < rules::kStatistics; ++s) {
            const auto stat = std::format("{}.stat.{}", at, kStatisticKeys[s]);
            v[stat] = std::format("{}", c.statistics[s]);
            v[stat + ".state"] = c.statistics[s] < start[s] ? "below" : "";
            v[std::format("{}.selected.{}", at, s)] =
                (selection.character == i && selection.statistic == s) ? "1" : "";
        }
        std::size_t j = 0;
        for (const auto skill : party.startSkills(i)) {
            v[std::format("{}.skill.{}", at, j++)] = skillName(skill);
        }
        for (const auto pick : c.picks) {
            const auto line = std::format("{}.skill.{}", at, j++);
            v[line] = pick >= 0 ? skillName(static_cast<std::size_t>(pick)) : std::string(global.at(kNone));
            v[line + ".state"] = pick >= 0 ? "" : "none";
        }
    }
    const auto selectedLine = party.characters().at(selection.character).classLine;
    for (std::size_t n = 0; n < rules.classes.size(); ++n) {
        v[std::format("creation.class.{}", n)] = className(n);
        v[std::format("creation.class.{}.state", n)] = n == selectedLine ? "selected" : "";
    }
    const auto offered = party.offeredSkills(selection.character);
    for (std::size_t n = 0; n < offered.size(); ++n) {
        v[std::format("creation.offered.{}", n)] = skillName(offered[n]);
    }
    v["creation.pool"] = std::format("{}", party.pool());
    v["creation.ready"] = party.ready() ? "1" : "";
    return [model = std::move(model)](std::string_view path) { return (*model)(path); };
}

} // namespace mm6r::ui
