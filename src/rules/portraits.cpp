#include "mm6r/rules/portraits.h"

#include "mm6r/core/random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

bool contains(const std::vector<int>& list, int value) {
    return std::ranges::find(list, value) != list.end();
}

int roll(std::mt19937& random, int count) {
    return count <= 0 ? 0 : core::below(random, count);
}

} // namespace

void stepFace(const PortraitRules& rules, FaceState& face, std::optional<int> condition, int ticks,
              const std::function<int(int)>& lengthOf, std::mt19937& random) {
    face.elapsed += ticks;
    const bool hurtRunning = contains(rules.hurt, face.expression) && face.elapsed < face.duration;
    if (condition) {
        if (!hurtRunning) {
            face = {.expression = *condition, .elapsed = 0, .duration = 0};
        }
        return;
    }
    if (face.elapsed < face.duration) {
        return;
    }
    face.elapsed = 0;
    if (face.expression == rules.neutral && roll(random, rules.idleOneIn) == 0) {
        const int d100 = roll(random, 100);
        for (const auto& [below, expression] : rules.idle) {
            if (d100 < below) {
                face.expression = expression;
                face.duration = lengthOf(expression) * rules.ticksPerSixteenth;
                return;
            }
        }
    }
    face.expression = rules.neutral;
    face.duration = rules.neutralLeast + roll(random, rules.neutralRandom);
}

bool reactFace(const PortraitRules& rules, FaceState& face, int expression,
               const std::function<int(int)>& lengthOf) {
    if (contains(rules.holding, face.expression) &&
        !(contains(rules.hurt, expression) && contains(rules.hurtReplaces, face.expression))) {
        return false;
    }
    face = {
        .expression = expression, .elapsed = 0, .duration = lengthOf(expression) * rules.ticksPerSixteenth};
    return true;
}

const PortraitRules::Reaction* reactionOf(const PortraitRules& rules, int number) {
    if (number <= 0 || static_cast<std::size_t>(number) >= rules.table.size()) {
        return nullptr;
    }
    return &rules.table[static_cast<std::size_t>(number)];
}

int reactionNamed(const PortraitRules& rules, std::string_view name) {
    const auto found = rules.reactions.find(name);
    return found != rules.reactions.end() ? found->second : 0;
}

int greetReaction(const PortraitRules& rules, int reputation) {
    return reactionNamed(rules, reputation < 0 ? "greetNpcBelowZero" : "greetNpc");
}

namespace {

bool readInt(const nlohmann::json& object, const char* key, int& out) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_number_integer()) {
        return false;
    }
    out = found->get<int>();
    return true;
}

bool readInts(const nlohmann::json& object, const char* key, std::vector<int>& out) {
    const auto found = object.find(key);
    if (found == object.end() || !found->is_array()) {
        return false;
    }
    for (const auto& value : *found) {
        if (!value.is_number_integer()) {
            return false;
        }
        out.push_back(value.get<int>());
    }
    return true;
}

// "sparks": {group: {"setOrAdd": [variables], "add": [variables]}}.
// "sparks": {change: {group: [variable or [first, last], ...]}}.
bool readSparks(const nlohmann::json& sparks, std::map<int, PortraitRules::Spark>& out) {
    if (!sparks.is_object()) {
        return false;
    }
    for (const auto& [change, groups] : sparks.items()) {
        std::string PortraitRules::Spark::* field = nullptr;
        if (change == "set") {
            field = &PortraitRules::Spark::set;
        } else if (change == "add") {
            field = &PortraitRules::Spark::add;
        } else if (change == "subtract") {
            field = &PortraitRules::Spark::subtract;
        }
        if (field == nullptr || !groups.is_object()) {
            return false;
        }
        for (const auto& [group, variables] : groups.items()) {
            if (!variables.is_array()) {
                return false;
            }
            for (const auto& entry : variables) {
                int first = 0;
                int last = 0;
                if (entry.is_number_integer()) {
                    first = last = entry.get<int>();
                } else if (entry.is_array() && entry.size() == 2 && entry[0].is_number_integer() &&
                           entry[1].is_number_integer()) {
                    first = entry[0].get<int>();
                    last = entry[1].get<int>();
                } else {
                    return false;
                }
                if (first > last) {
                    return false;
                }
                for (int variable = first; variable <= last; ++variable) {
                    out[variable].*field = group;
                }
            }
        }
    }
    return true;
}

} // namespace

Result<PortraitRules> parsePortraitRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    PortraitRules out;
    const auto entry = root.find("portraits");
    if (entry == root.end()) {
        return out;
    }
    const auto at = std::format("{}: portraits", source);
    if (!entry->is_object()) {
        return makeError("an object is required", at);
    }
    const auto& p = *entry;
    bool ok = readInt(p, "neutral", out.neutral) && readInt(p, "neutralLeast", out.neutralLeast) &&
              readInt(p, "neutralRandom", out.neutralRandom) && readInt(p, "idleOneIn", out.idleOneIn) &&
              readInts(p, "hurt", out.hurt) && readInts(p, "holding", out.holding) &&
              readInts(p, "hurtReplaces", out.hurtReplaces) &&
              readInt(p, "ticksPerSixteenth", out.ticksPerSixteenth);
    if (const auto reactions = p.find("reactions"); ok && reactions != p.end()) {
        ok = reactions->is_object() && readInt(*reactions, "killPercent", out.killPercent) &&
             readInt(*reactions, "strongHitPoints", out.strongHitPoints) &&
             readInt(*reactions, "valuableItem", out.valuableItem);
        if (ok) {
            // The numbers that are no reactions; the last three may be absent.
            const std::array<std::pair<std::string_view, int*>, 6> numbers{{
                {"killPercent", &out.killPercent},
                {"strongHitPoints", &out.strongHitPoints},
                {"valuableItem", &out.valuableItem},
                {"fallSpeed", &out.fallSpeed},
                {"houseFirst", &out.houseFirst},
                {"houseLast", &out.houseLast},
            }};
            for (const auto& [key, value] : reactions->items()) {
                ok = ok && value.is_number_integer();
                if (!ok) {
                    break;
                }
                int* number = nullptr;
                for (const auto& [name, field] : numbers) {
                    number = name == key ? field : number;
                }
                if (number != nullptr) {
                    *number = value.get<int>();
                } else {
                    out.reactions[key] = value.get<int>();
                }
            }
        }
    }
    if (const auto sparks = p.find("sparks"); ok && sparks != p.end()) {
        ok = readSparks(*sparks, out.eventSparks);
    }
    // Each reaction: two speech kinds, then five faces; 0 none.
    constexpr std::size_t kSpeechKinds = 2;
    constexpr std::size_t kReactionSize = kSpeechKinds + 5;
    if (const auto table = p.find("table"); ok && table != p.end() && table->is_array()) {
        for (const auto& row : *table) {
            ok = row.is_array() && row.size() == kReactionSize;
            if (!ok) {
                break;
            }
            PortraitRules::Reaction reaction;
            for (std::size_t i = 0; i < kReactionSize && ok; ++i) {
                ok = row[i].is_number_unsigned();
                const int value = ok ? row[i].get<int>() : 0;
                if (value != 0) {
                    (i < kSpeechKinds ? reaction.speech : reaction.faces).push_back(value);
                }
            }
            out.table.push_back(std::move(reaction));
        }
    }
    const auto conditions = p.find("conditions");
    ok = ok && conditions != p.end() && conditions->is_object();
    if (ok) {
        for (const auto& [key, value] : conditions->items()) {
            ok = ok && value.is_number_integer();
            if (ok) {
                out.conditions[key] = value.get<int>();
            }
        }
    }
    const auto pictures = p.find("pictures");
    ok = ok && pictures != p.end() && pictures->is_object();
    if (ok) {
        for (const auto& [key, value] : pictures->items()) {
            ok = ok && value.is_string();
            if (ok) {
                out.pictures[key] = value.get<std::string>();
            }
        }
    }
    const auto idle = p.find("idle");
    ok = ok && idle != p.end() && idle->is_array();
    if (ok) {
        for (const auto& band : *idle) {
            ok = ok && band.is_array() && band.size() == 2 && band[0].is_number_integer() &&
                 band[1].is_number_integer();
            if (ok) {
                out.idle.emplace_back(band[0].get<int>(), band[1].get<int>());
            }
        }
    }
    if (!ok || out.idleOneIn < 1 || out.neutralRandom < 1) {
        return makeError("a field is missing or of the wrong kind", at);
    }
    return out;
}

Result<PortraitRules> loadPortraitRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parsePortraitRules(text.value(), file.generic_string());
}

} // namespace mm6r::rules
