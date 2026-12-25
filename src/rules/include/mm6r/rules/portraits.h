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
    // Outdoors, falling faster than `fallSpeed` and not flying, everyone
    // reacts `falling` (found in the exe at 0x46601a); 0 never. Into a house
    // of `houseFirst` to `houseLast` the selected one reacts `enterHouse`
    // (0x43c782). A street person begged, threatened or bribed where its
    // greeting allows it: `begged`, `threatened`, `bribed`, else
    // `begRefused`, `threatRefused`, `bribeRefused` (0x4a3eeb to 0x4a41f1).
    // Brought back from the party's death, one able to act: `revived`
    // (0x4540e3). Asked indoors whether to go to another map while the
    // party's alarm is up, the selected one: `leaveInDanger` (0x43a29f). One
    // who shoots the bow: `shoot` (0x42a0fa). A tavern's tip newly picked,
    // the selected one: `tip` (0x49f7b8). Made weak by a walk short of food,
    // each one not weak before: `weakened` (0x42c18c). A spell book read
    // without the skill: `noSpellSkill` (0x459a94).
    int fallSpeed = 0;
    int houseFirst = 0;
    int houseLast = 0;
    // The sparks an event shows over the face of each character whose
    // variable it changes, with the quest's sound (`sparks`; found in the exe:
    // Set 0x4407e0, Add 0x4412b0, Subtract 0x4420e0 call 0x4358f0 and then
    // 0x48eb40 with sound 20001; doverlay.bin names a group of dsft.bin for
    // each), by the event's variable: the group for each change, empty for
    // none.
    struct Spark {
        std::string set;
        std::string add;
        std::string subtract;
    };
    std::map<int, Spark> eventSparks;
};

// The reaction `number`; nullptr for none.
[[nodiscard]] const PortraitRules::Reaction* reactionOf(const PortraitRules& rules, int number);
// The number of the reaction named `name` (PortraitRules::reactions); 0 for
// none.
[[nodiscard]] int reactionNamed(const PortraitRules& rules, std::string_view name);
// What the selected character says as a talk with an NPC opens, the party's
// reputation (rules::partyReputation) `reputation`: greetNpc, below 0
// greetNpcBelowZero (read from the exe, 0x43c075; FUN_0047d600).
[[nodiscard]] int greetReaction(const PortraitRules& rules, int reputation);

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
