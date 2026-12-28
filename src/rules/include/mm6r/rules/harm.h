#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// What hurts and heals the characters by itself (08): facts of the exe
// (ADR-0013), the `harm` object of a rules file such as rules/mm6.json.
// Conditions by their index in the order of saves
// (rules::Character::conditions).
struct HarmRules {
    std::size_t asleep = 0;
    std::size_t unconscious = 0;
    std::size_t dead = 0;
    std::size_t stoned = 0;
    std::size_t eradicated = 0;
    // Hurt to this many hit points or below, or killed, the armour worn
    // breaks.
    int armorBreaksAt = 0;
    // The conditions that take a character out of action: with all four out,
    // the first asleep wakes, else the party dies.
    std::vector<std::size_t> out;
    // The party's death: `deathDays` pass, every condition goes, everyone has
    // `deathHitPoints`, the gold carried is lost (`deathLosesGold`; the bank
    // keeps its), and the party is put on `deathMap` at `deathAt` (map units)
    // facing `deathYaw` (2048 to a turn).
    // Before that the video `deathVideo` plays over the screen with the sound
    // `deathSound` of dsounds.bin, whatever brings the party back.
    std::string deathVideo;
    std::uint32_t deathSound = 0;
    int deathDays = 0;
    // Everyone gets the award `deathAward` (Awards.txt), its text with how
    // many times the party died.
    int deathAward = 0;
    int deathHitPoints = 0;
    bool deathLosesGold = false;
    std::string deathMap;
    std::array<int, 3> deathAt{};
    int deathYaw = 0;
    // With Guardian Angel on the party it keeps this percent of the gold
    // carried, by the spell's mastery (Basic, Expert, Master; the user's
    // design; half at any in the exe: deviations S17).
    std::array<int, 3> deathAngelGoldKept{};
    // Every `itemMinutes` of game time a worn item that is not broken gives
    // a hit point (`regenerationSpecials` of an item numbered below
    // `specialsBelow`, or one of `regenerationItems`), a spell point
    // (`manaSpecials`), or takes a hit point (`drainItems`); one each
    // however many such items.
    int itemMinutes = 0;
    std::vector<std::int32_t> regenerationSpecials;
    std::vector<std::int32_t> regenerationItems;
    std::vector<std::int32_t> manaSpecials;
    std::vector<std::int32_t> drainItems;
    std::int32_t specialsBelow = 0;
    // A worn item of one of these specials, or one of `recoveryItems` (the
    // user's choice, deviations I17), makes the recovery pass
    // `recoveryPercent` faster (read from the exe: of Recovery).
    std::vector<std::int32_t> recoverySpecials;
    std::vector<std::int32_t> recoveryItems;
    int recoveryPercent = 0;
    // Standing in water, every `drowningSeconds` of game time each loses
    // `drowningPercent` % of its full hit points.
    int drowningSeconds = 0;
    int drowningPercent = 0;
    // A hurt of a kind (an event's DamagePlayer, a spell's, a monster's):
    // halved again and again, at most `resistHalvings` times, while a roll
    // below `resistRoll` + the resistance + the effect of Luck comes to
    // `resistRoll` or more; the resistance (as in saves) of each kind of
    // `resistedKinds`, none for `physicalKind`; any other kind is not
    // resisted.
    int resistRoll = 0;
    int resistHalvings = 0;
    int physicalKind = 0;
    std::vector<std::pair<int, std::size_t>> resistedKinds; // {kind, resistance}
    // Not of the rules file: the party takes no harm at all (--god, for
    // checks).
    bool invulnerable = false;
};

[[nodiscard]] core::Result<HarmRules> parseHarmRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<HarmRules> loadHarmRules(const std::filesystem::path& file);

// Hurts `character` by `amount` of no kind a resistance takes (a fall, the
// water), at the clock's `now` (read from the exe): it wakes; below 1 hit
// point it dies when its hit points and `endurance` (its base Endurance
// with the items') come below 1, else it falls unconscious; hurt to
// `armorBreaksAt` or killed, the armour it wears breaks. Whether its hit
// points changed; with `invulnerable` nothing changes, but it says so as if
// they had, for the faces and voices of the hurt (the user's wish).
bool harm(const HarmRules& rules, Character& character, int amount, int endurance, std::int64_t now);

// What is left of a hurt of `amount` of kind `kind` to a character of
// `resistances` (as in saves) and Luck of effect `luck` (read from the
// exe), each roll by `random`.
[[nodiscard]] int resistedDamage(const HarmRules& rules, int kind, int amount,
                                 std::span<const int> resistances, int luck, std::mt19937& random);

// What the exe looks at every frame: at minus its `fullHitPoints` or below a
// character dies, else below 1 it falls unconscious (and stays so until its
// hit points are above 0 again).
void checkHitPoints(const HarmRules& rules, Character& character, int fullHitPoints, std::int64_t now);

// Whether a burst hurts `character`: not dead, stoned nor eradicated (read
// from the exe).
[[nodiscard]] bool burstHurts(const HarmRules& rules, const Character& character) noexcept;

// Whether `character` is out of action.
[[nodiscard]] bool outOfAction(const HarmRules& rules, const Character& character) noexcept;

// With all of `party` out of action: the first asleep wakes (`Woke`), or
// there is none to wake (`Died`); else `Fine`.
enum class PartyState : std::uint8_t { Fine, Woke, Died };
[[nodiscard]] PartyState wakeOrDie(const HarmRules& rules, std::span<Character> party);

// The characters after the party's death: no condition, `deathHitPoints`
// each (the spell points stay).
void raiseParty(const HarmRules& rules, std::span<Character> party);

// The gold carried left after the party's death: by Guardian Angel of
// `angelMastery` (1 to 3) a part of it; with none (0) nothing if
// `deathLosesGold`.
[[nodiscard]] std::int64_t goldAfterDeath(const HarmRules& rules, std::int64_t gold,
                                          int angelMastery) noexcept;

// What the worn items of `character` do every `itemMinutes`.
struct WornEffects {
    bool regeneration = false;
    bool mana = false;
    bool drain = false;
};
[[nodiscard]] WornEffects wornEffects(const HarmRules& rules, const Character& character) noexcept;

// How fast the recovery of `character` passes, in percent of the clock:
// `recoveryPercent` more with a worn item that is not broken of one of
// `recoverySpecials`, of any number (read from the exe).
[[nodiscard]] int recoveryRate(const HarmRules& rules, const Character& character) noexcept;

// What a worn item does past the values of the character window (06, the
// user's design): a hit point or a spell point every `itemMinutes`, or one
// taken; the recovery `least` percent faster; a blow's recovery `least`
// less; `least` to `most` more of `element`; healing by a part of the
// damage; pushing harder; `least` times the damage to the monsters of
// `kinds`; arrows that burst. One that does nothing for another doing it
// (`over`) does not count.
struct WornPower {
    enum class Kind : std::uint8_t {
        Regeneration,
        Mana,
        Drain,
        Recovery,
        Swift,
        Element,
        Drains,
        Force,
        Slays,
        Explodes,
    };
    Kind kind = Kind::Regeneration;
    EquipmentSlot slot = EquipmentSlot::MainHand;
    bool counts = true;
    std::optional<EquipmentSlot> over{};
    std::string element{};
    int least = 0;
    int most = 0;
    CombatRules::Kinds kinds{};
};

// The powers of the items `character` wears, by their slots (none of a
// broken one): of each kind that works once (regeneration, mana, drain,
// recovery) the first counts; of swiftness that of the weapon setting a
// blow's recovery (slowestWeapon), and the bow's.
[[nodiscard]] std::vector<WornPower> wornPowers(const HarmRules& rules, const CombatRules& combat,
                                                const data::ItemTable& items, const Character& character);

// One `itemMinutes` step of the worn items (read from the exe): one living
// (not dead, not eradicated) gets a hit point, no more than its
// `fullHitPoints`, and wakes from unconsciousness above 0; a spell point, no
// more than `fullSpellPoints`; the drain takes a hit point from one living,
// knocks it out below 0 and kills it when its hit points and `endurance`
// come below 1.
void wornStep(const HarmRules& rules, Character& character, int fullHitPoints, int fullSpellPoints,
              int endurance, std::int64_t now);

} // namespace mm6r::rules
