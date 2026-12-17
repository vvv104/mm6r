#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// How the game's sounds are heard (the `sounds` object of rules/mm6.json,
// read from the exe, 08). A sound of the world is as loud as the party
// stands near it: full where it is, falling evenly to nothing at `hearing`
// map units away, and to one side as it is to that side of the party.
//
// A monster makes its sounds of dmonlist.bin as it begins an action: its
// attack as it strikes, shoots or casts, its death as it begins to die, its
// hit as it is stunned; and, by chance (in a hundred), its hit as it begins
// to go at the party (`pursuing`), its fidget as it begins to fidget
// (`fidgeting`) or to stand (`standing`).
//
// The party's footsteps (`steps`) sound while it goes on the ground at
// `least` units a second or more, of what it walks on: indoors of `wood`,
// or `water` on a face of water; outdoors of `wood` on a building, on the
// terrain by the tile set of the cell's tile group (`tileSets`, `tiles`
// for the others, `dirt` for the tiles below the groups). Running forward
// sounds `run` from the walking sound's number. Once they stop they wait
// `restart` ticks before they sound again. In the air no higher than
// `nearGround` above the floor (a hop down a slope) counts as on the ground
// (found in the exe: 0x463ca2 indoors, 0x4650af outdoors).
struct Steps {
    float least = 0.0f;
    std::int32_t restart = 0;
    float nearGround = 0.0f;
    std::int32_t run = 0;
    std::uint32_t wood = 0;
    std::uint32_t water = 0;
    std::uint32_t dirt = 0;
    std::uint32_t tiles = 0;
    std::map<std::uint16_t, std::uint32_t> tileSets;
};

//
// A character's blow sounds by the skill of the weapon in its main hand
// (`swings`, the skills of ITEMS.TXT, any letter case), `unarmed` without
// one or with another; a shot by its bow's ("Bow").
struct SoundRules {
    float hearing = 0.0f;
    int pursuing = 0;
    int fidgeting = 0;
    int standing = 0;
    // The pitch of the sounds of a monster made smaller (Shrinking Ray), by
    // the spell's power: the first that of 2, the last of any above.
    std::vector<float> shrunk;
    std::map<std::string, std::uint32_t, std::less<>> swings; // by the skill in lower case
    std::uint32_t unarmed = 0;
    Steps steps;
    // The doors' sound of each map by its number (MapStats.txt's, the first
    // 1): the one a door makes over and over as it moves, the next as it
    // stops; 0 or past the list, none.
    std::vector<std::uint32_t> doors;
    // The sounds of single happenings by our names for them (`named`):
    // chest (a chest opens), teleport (an event moves the party on its map),
    // gold (the party's gold changes), turnsBegin and turnsEnd (the
    // turn-based mode), enterHouse and leaveHouse, error (an action
    // refused), openBook and closeBook, explosion, arrowHit, splash,
    // maleYell and femaleYell, button, pageUp and pageDown (the spellbook's);
    // at the party's making plus, minus, skill and selectCharacter; quest (an
    // event's change of a character).
    std::map<std::string, std::uint32_t, std::less<>> named;
    // A sound behind the party is quieter (`behindGain` of its loudness)
    // and duller (cut above `behindCutoff` Hz), the more the more behind it
    // is (the user's design: the exe only turns a sound to its side).
    float behindGain = 1.0f;
    float behindCutoff = 0.0f;
    // The voice of the keeper of a house by its picture (2DEvents.txt's,
    // numbered from 1; 0 none): its lines are `voiceLines` + 100 × the
    // voice + the line, the greeting `greeting` as the party comes in.
    // Missiles (objects of dobjlist.bin): those of `explodes`
    // sound the explosion (named) where they strike, but one whose burst is
    // `quietBurst`; those of `arrows` the arrow's hit (named) as they strike
    // the party.
    std::vector<std::uint16_t> explodes;
    std::uint16_t quietBurst = 0;
    std::vector<std::uint16_t> arrows;
    // A character's speech: the kind `kind` in the voice `voice` (its
    // portrait) is `speechFirst` + `speechPerVoice` × the voice + 2 × the
    // kind + one of its takes (`speechTakes`, by kind and voice).
    std::uint32_t speechFirst = 0;
    std::uint32_t speechPerVoice = 0;
    std::vector<std::vector<int>> speechTakes;
    std::vector<int> keeperVoices;
    std::uint32_t voiceLines = 0;
    int greeting = 0;
    // At an entrance that asks first (a castle's guard; read from the exe):
    // greeted as it is asked, the line `goingIn` as the party goes in; by the
    // house of `entranceLines` another once the quest bit `quest` is set, and one as
    // the party turns back (0 none).
    struct Door {
        int turnedBack = 0;
        std::int32_t quest = 0;
        int goingIn = 0;
    };
    int goingIn = 0;
    std::map<std::uint32_t, Door> entranceLines; // by the number of 2DEvents.txt
    // The keepers' other lines, by the picture of the house (read from the
    // exe): `noGold` as the party has too little gold; `served`, `room`,
    // `drink`, `food` as it pays; `notReady` as it lacks the experience to
    // train; `stranger` in place of the greeting to one not of the guild. As
    // it leaves: `left`, `leftDealt` after a deal (bought, sold, identified,
    // repaired), `leftRich` without one with more than `rich` gold; that last
    // a character able to act answers `answerTicks` later with the reaction
    // `answer` (portraits.reactions).
    std::map<int, std::map<std::string, int, std::less<>>> keeperSays;
    std::int64_t rich = 0;
    std::string answer;
    int answerTicks = 0;
};

// The take `take` (below rules::speechTakeCount) of the speech kind `kind`
// in the voice `voice`; 0 for none.
[[nodiscard]] int speechTakeCount(const SoundRules& rules, int kind, int voice);
[[nodiscard]] std::uint32_t speechSound(const SoundRules& rules, int kind, int voice, int take);

// The line `line` of the keeper of a house of picture `picture`; 0 for one
// without a voice.
[[nodiscard]] std::uint32_t keeperLine(const SoundRules& rules, int picture, int line);

// What that keeper says of `said` (SoundRules::keeperSays); 0 for nothing.
[[nodiscard]] std::uint32_t keeperSays(const SoundRules& rules, int picture, std::string_view said);

// The sound named `name` (SoundRules::named); 0, none, without it.
[[nodiscard]] std::uint32_t namedSound(const SoundRules& rules, std::string_view name);

// The sound of a blow with a weapon of `skill` (empty: none).
[[nodiscard]] std::uint32_t swingSound(const SoundRules& rules, std::string_view skill);

[[nodiscard]] core::Result<SoundRules> parseSoundRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
