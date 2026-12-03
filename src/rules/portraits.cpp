#include "mm6r/rules/portraits.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

bool contains(const std::vector<int>& list, int value) {
    return std::ranges::find(list, value) != list.end();
}

int roll(std::mt19937& random, int count) {
    return count <= 0 ? 0 : std::uniform_int_distribution<int>(0, count - 1)(random);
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
        ok = reactions->is_object() && readInt(*reactions, "lookUp", out.lookUpFace) &&
             readInt(*reactions, "lookDown", out.lookDownFace) && readInt(*reactions, "yell", out.yellFace) &&
             readInt(*reactions, "learnSpell", out.learnSpellFace) &&
             readInt(*reactions, "readScroll", out.readScrollFace) &&
             readInt(*reactions, "lackSkill", out.lackSkillFace) &&
             readInts(*reactions, "deposit", out.depositFaces) && readInts(*reactions, "hit", out.hitFaces) &&
             readInts(*reactions, "miss", out.missFaces) &&
             readInts(*reactions, "killWeak", out.killWeakFaces) &&
             readInts(*reactions, "killStrong", out.killStrongFaces) &&
             readInt(*reactions, "killPercent", out.killPercent) &&
             readInt(*reactions, "strongHitPoints", out.strongHitPoints);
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
