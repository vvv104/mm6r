#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/appraisal.h"
#include "mm6r/rules/arena.h"
#include "mm6r/rules/bounties.h"
#include "mm6r/rules/casting.h"
#include "mm6r/rules/chests.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/clock.h"
#include "mm6r/rules/combat.h"
#include "mm6r/rules/decorations.h"
#include "mm6r/rules/entrances.h"
#include "mm6r/rules/exploration.h"
#include "mm6r/rules/harm.h"
#include "mm6r/rules/hirelings.h"
#include "mm6r/rules/hit_marks.h"
#include "mm6r/rules/house_pictures.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/journeys.h"
#include "mm6r/rules/monster_acts.h"
#include "mm6r/rules/monster_blows.h"
#include "mm6r/rules/monster_card.h"
#include "mm6r/rules/monster_record.h"
#include "mm6r/rules/movement.h"
#include "mm6r/rules/music.h"
#include "mm6r/rules/new_game.h"
#include "mm6r/rules/notes.h"
#include "mm6r/rules/objects.h"
#include "mm6r/rules/party_creation.h"
#include "mm6r/rules/portraits.h"
#include "mm6r/rules/potions.h"
#include "mm6r/rules/quick_reference.h"
#include "mm6r/rules/rest.h"
#include "mm6r/rules/saves.h"
#include "mm6r/rules/shop.h"
#include "mm6r/rules/sky.h"
#include "mm6r/rules/sounds.h"
#include "mm6r/rules/spawn.h"
#include "mm6r/rules/story.h"
#include "mm6r/rules/street.h"
#include "mm6r/rules/tavern.h"
#include "mm6r/rules/temple.h"
#include "mm6r/rules/trade.h"
#include "mm6r/rules/travel.h"
#include "mm6r/rules/treasure_gold.h"
#include "mm6r/rules/turns.h"
#include "mm6r/rules/used_items.h"
#include "mm6r/rules/weather.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace mm6r::rules {

// Every rule of a profile (04), loaded at once.
struct Ruleset {
    std::string profile;    // "mm6", "enhanced"
    std::uint64_t hash = 0; // of the merged rules, as canonical JSON (saves keep it)
    Movement movement;
    Travel travel;
    Clock clock;
    Exploration exploration;
    Entrances entrances;
    ArtifactRules artifacts;
    TempleRules temples;
    RestRules rest;
    PotionRules potions;
    UsedItemRules usedItems;
    PilgrimageRules pilgrimage;
    BountyRules bounties;
    StoryRules story;
    ArenaRules arena;
    HarmRules harm;
    ChestRules chests;
    AppraisalRules appraisal;
    TreasureGold treasureGold;
    DecorationContents decorationContents;
    QuickReferenceRules quickReference;
    MonsterCardRules monsterCard;
    HitMarkRules hitMarks;
    SpawnRules spawn;
    MonsterRecordRules monsterRecord;
    MonsterActRules monsterActs;
    TurnRules turns;
    SoundRules sounds;
    MusicRules music;
    WeatherRules weather;
    SkyRules sky;
    CombatRules combat;
    MonsterBlowRules monsterBlows;
    CastingRules casting;
    ObjectRules objects;
    TavernRules tavern;
    HirelingRules hirelings;
    StreetRules street;
    PortraitRules portraits;
    NoteTabs notes;
    NewGame newGame;
    SaveRules saves;
    HousePictures housePictures;
    Journeys journeys;
    CharacterRules characters;
    PartyCreationRules creation;
    TradeRules trade;
    ShopRules shops;
};

// The rules of `profile` from the directory `dir` as one JSON text (04):
// `<profile>.json` on top of the profile it `extends` (and so on down), then
// every `user/*.json` of `dir` in the order of their names, each a JSON
// Merge Patch (RFC 7396) of what is below it. The text is canonical: keys
// sorted, no spaces, so equal rules give equal text.
[[nodiscard]] core::Result<std::string> mergeRules(const std::filesystem::path& dir,
                                                   std::string_view profile);

// The rules of `profile` from `dir`, merged as mergeRules does and read
// into each part; any part that does not read fails the whole, naming the
// field. The `profile` field of the merged rules must name `profile`.
[[nodiscard]] core::Result<Ruleset> loadRuleset(const std::filesystem::path& dir, std::string_view profile);

// FNV-1a, 64 bits, of `text`.
[[nodiscard]] std::uint64_t rulesHash(std::string_view text) noexcept;

} // namespace mm6r::rules
