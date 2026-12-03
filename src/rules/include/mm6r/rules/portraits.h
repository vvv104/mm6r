#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// The expressions of the characters' portraits (`portraits` of
// rules/mm6.json, read from the exe, ADR-0013); the expressions are those of
// dpft.bin, their time in ticks of 1/128 s.
struct PortraitRules {
    int neutral = 1;
    // A condition's face, by the key of the condition; the first of the
    // conditions' priority that is set shows.
    std::map<std::string, int> conditions;
    // The pictures of the dead and the eradicated, of icons.lod.
    std::map<std::string, std::string> pictures; // condition key -> picture
    // Neutral for least + a roll below `neutralRandom` ticks; then one in
    // `idleOneIn` an idle expression, by a roll of 100 in its bands.
    int neutralLeast = 32;
    int neutralRandom = 256;
    int idleOneIn = 5;
    std::vector<std::pair<int, int>> idle; // {roll below, expression}
    // Hurt: one of these.
    std::vector<int> hurt;
    // The faces a reaction does not replace, but by one of `hurt` those of
    // `hurtReplaces`.
    std::vector<int> holding;
    std::vector<int> hurtReplaces;
    int ticksPerSixteenth = 8;
    // The faces of the selected character as the view is tilted up and down
    // and as it yells (`reactions`; 0: none).
    int lookUpFace = 0;
    int lookDownFace = 0;
    int yellFace = 0;
    // A spell learned from a book, a message scroll read (read from the exe).
    int learnSpellFace = 0;
    int readScrollFace = 0;
    // An item the character has not the skill to wear (read from the exe).
    int lackSkillFace = 0;
    // Gold put in the bank: one of these (read from the exe).
    std::vector<int> depositFaces;
    // The striker's face after a blow (read from the exe, reactions 0x33,
    // 0x34, 1 and 2 of FUN_00488ca0; one of each list): hand to hand a hit
    // makes one of `hitFaces`, a miss or a blow that does nothing one of
    // `missFaces`; a kill, hand to hand or shot, in `killPercent` of a
    // hundred one of `killWeakFaces` (the monster's full hit points below
    // `strongHitPoints`) or `killStrongFaces`, else hand to hand a hit's.
    // A shot that misses, or a miss for the striker's condition, makes none.
    std::vector<int> hitFaces;
    std::vector<int> missFaces;
    std::vector<int> killWeakFaces;
    std::vector<int> killStrongFaces;
    int killPercent = 0;
    int strongHitPoints = 0;
};

// A character's face: its expression, how long it has shown and is to.
struct FaceState {
    int expression = 1;
    int elapsed = 0;
    int duration = 0;
};

// A step of `ticks` (read from the exe): a condition's face, `condition`,
// shows (a hurt face running out first); else the face runs out and goes
// neutral, or from neutral, one time in idleOneIn, an idle expression.
// `lengthOf` gives an expression's length in 1/16 s (dpft.bin).
void stepFace(const PortraitRules& rules, FaceState& face, std::optional<int> condition, int ticks,
              const std::function<int(int)>& lengthOf, std::mt19937& random);
// A reaction, `expression` for its length; false where the face holds.
bool reactFace(const PortraitRules& rules, FaceState& face, int expression,
               const std::function<int(int)>& lengthOf);

[[nodiscard]] core::Result<PortraitRules> parsePortraitRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<PortraitRules> loadPortraitRules(const std::filesystem::path& file);

} // namespace mm6r::rules
