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
    // A character's reactions, by number (`table`, read from the exe): it
    // says one of the speech kinds (rules::speechSound) and makes one of the
    // faces; either list may be empty.
    struct Reaction {
        std::vector<int> speech;
        std::vector<int> faces;
    };
    std::vector<Reaction> table;
    // The numbers of the reactions by what they answer (`reactions`, read
    // from the exe): lookUp, lookDown and yell (the selected character's as
    // the view is tilted and as it yells); learnSpell, readScroll, lackSkill
    // (an item it has not the skill to wear), deposit (gold put in the
    // bank), hurt; heal and donate (a temple's), train, teach (a mastery
    // bought), noGold (a hire or a bribe without the gold), hired, bribed.
    // The striker's after a blow: hand to hand a hit `hit`, a miss or a blow
    // that does nothing `miss`; a kill, hand to hand or shot, in
    // `killPercent` of a hundred `killWeak` (the monster's full hit points
    // below `strongHitPoints`) or `killStrong`, else hand to hand a hit's. A
    // shot that misses, or a miss for the striker's condition, makes none.
    // An item identified by the skill: `identifiedValuable` if it is worth
    // `valuableItem` or more, else `identifiedCheap`; not: `identifyFailed`;
    // repaired `repaired`, not `repairFailed` (read from the exe, 0x41c61e).
    std::map<std::string, int, std::less<>> reactions;
    int killPercent = 0;
    int strongHitPoints = 0;
    int valuableItem = 0;
    // The sparks an event shows over the face of each character whose
    // variable it sets or adds to (`sparks`, read from the exe: doverlay.bin
    // names a group of dsft.bin for each), by the event's variable: the
    // group, and whether only Add shows it.
    struct Spark {
        std::string group;
        bool addOnly = false;
    };
    std::map<int, Spark> eventSparks;
};

// The reaction `number`; nullptr for none.
[[nodiscard]] const PortraitRules::Reaction* reactionOf(const PortraitRules& rules, int number);
// The number of the reaction named `name` (PortraitRules::reactions); 0 for
// none.
[[nodiscard]] int reactionNamed(const PortraitRules& rules, std::string_view name);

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
