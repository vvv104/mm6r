# 04. Rules, skills and classes

## Goal

All skill and class rules are data. The engine knows only **effect types**; levels, caps, prices and numbers come from `rules/*.json`.

- Profile **`mm6`** — the original mechanics: mastery Basic / Expert / Master; a class either can learn a skill up to Master or cannot learn it at all.
- **`enhanced`** — not one profile but any choice of features from a list, at least one (ADR-0016); `enhanced.json` below stands for the layers of the features picked. Those of this document: Grandmaster and a mastery cap for every "class × skill" pair, taking the promotion tier into account, with the Grandmaster trainers.
- The features are picked at the start of the game, stored in the save, and cannot be changed mid-game; with none picked the game is `mm6`.

## Concepts

Skill = **level** (1…`maxSkillLevel`, bought with skill points) + **mastery** (bought from a trainer).

| Mastery | Code | mm6 | enhanced |
| --- | --- | --- | --- |
| None | `None` | yes | yes |
| Basic | `Basic` | yes | yes |
| Expert | `Expert` | yes | yes |
| Master | `Master` | yes | yes |
| Grandmaster | `Grandmaster` | no | yes |

MM6 skills (31; cross-check with `skilldes.txt`):

| Category | Skills |
| --- | --- |
| Weapon | Staff, Sword, Dagger, Axe, Spear, Bow, Mace, Blaster |
| Armor | Leather, Chain, Plate, Shield |
| Magic | Fire, Air, Water, Earth, Spirit, Mind, Body, Light, Dark |
| Misc | Identify Item, Merchant, Repair Item, Body Building, Meditation, Perception, Diplomacy, Thievery, Disarm Trap, Learning |

Classes are lines of three tiers (tier 0/1/2):

| Line | Tier 0 | Tier 1 | Tier 2 |
| --- | --- | --- | --- |
| Knight | Knight | Cavalier | Champion |
| Paladin | Paladin | Crusader | Hero |
| Archer | Archer | Battle Mage | Warrior Mage |
| Cleric | Cleric | Priest | High Priest |
| Sorcerer | Sorcerer | Wizard | Arch Mage |
| Druid | Druid | Great Druid | Arch Druid |

## C++ model (`src/rules`)

```cpp
enum class Mastery : uint8_t { None, Basic, Expert, Master, Grandmaster };
enum class SkillCategory : uint8_t { Weapon, Armor, Magic, Misc };
using SkillId = uint16_t; using ClassLineId = uint8_t;

struct PerLevelBonus {            // bonus = k * skillLevel
    enum class Stat : uint8_t { Attack, Damage, ArmorClass, Recovery,
                                ResistAll, SpellPoints, HitPoints } stat;
    float k;
};
struct Flag {
    enum class Kind : uint8_t { OffHandAllowed, NoArmorRecoveryPenalty,
                                DoubleShot, IgnoreArmor, HalfPhysDamage } kind;
};
struct SpellAccess { Mastery maxSpellMastery; };
using Effect = std::variant<PerLevelBonus, Flag, SpellAccess>;

struct MasteryDef {
    uint8_t  minSkillLevel = 0;
    uint32_t trainCost = 0;
    std::vector<Effect> effects;   // cumulative with lower tiers
};
struct SkillDef {
    SkillId id; std::string key; SkillCategory category;
    uint16_t originalIndex;        // skilldes.txt row -> name/description
    std::array<std::optional<MasteryDef>, 5> mastery;
};
struct ClassTier { std::string key; uint16_t originalIndex; };
struct ClassLineDef {
    ClassLineId id; std::string key;
    std::array<ClassTier, 3> tiers;
    std::unordered_map<SkillId, std::array<Mastery, 3>> caps; // no entry = unavailable
};
struct TrainerDef {
    std::string key, mapKey;
    std::optional<uint16_t> originalNpc;
    std::optional<glm::ivec3> position;
    SkillId skill; Mastery teaches;
    uint8_t minCharLevel = 0, minTier = 0;
};
struct Ruleset {
    std::string profile; uint32_t hash; uint8_t maxSkillLevel = 60;
    std::vector<SkillDef> skills;
    std::vector<ClassLineDef> classes;
    std::vector<TrainerDef> trainers;
    Mastery cap(ClassLineId, uint8_t tier, SkillId) const;
    bool canTrain(const game::Character&, SkillId, Mastery target) const;
};
```

Bonuses are computed by a single function `rules::collectEffects(const Character&) -> EffectSummary`; combat, UI and magic read only its result.

## File format

JSON, checked by the readers of its parts (M7): each reads its part into C++ structures and names the path of the first field that is wrong (`rules.json: classes[2].hitPoints.perLevel`); a separate JSON Schema is not kept, since it would repeat the readers and could disagree with them. Objects are addressed by text keys; numeric ids are assigned by the loader.

`rules/mm6.json` (fragment; **the numbers are placeholders**, the real values are taken from the original in M7):

```json
{
  "profile": "mm6",
  "maxSkillLevel": 60,
  "skills": {
    "sword": {
      "category": "weapon", "originalIndex": 1,
      "mastery": {
        "basic":  { "effects": [ { "bonus": "attack", "k": 1 } ] },
        "expert": { "minSkillLevel": 4,  "trainCost": 2000, "effects": [ { "flag": "offHandAllowed" } ] },
        "master": { "minSkillLevel": 12, "trainCost": 5000, "effects": [ { "bonus": "recovery", "k": 1 } ] }
      }
    }
  },
  "classes": {
    "knight": {
      "tiers": ["knight", "cavalier", "champion"],
      "caps": { "sword": ["master", "master", "master"] }
    }
  }
}
```

`rules/enhanced.json` — differences only:

```json
{
  "profile": "enhanced",
  "extends": "mm6",
  "skills": {
    "sword": { "mastery": { "grandmaster": { "minSkillLevel": 20, "trainCost": 10000,
                                             "effects": [ { "bonus": "damage", "k": 1 } ] } } }
  },
  "classes": {
    "knight":   { "caps": { "sword": ["expert", "master", "grandmaster"] } },
    "sorcerer": { "caps": { "fire": ["expert", "master", "grandmaster"], "sword": null } }
  },
  "trainers": {
    "gm_sword": { "map": "oute3", "position": [1200, -3400, 0], "skill": "sword",
                  "teaches": "grandmaster", "minCharLevel": 30, "minTier": 2 }
  }
}
```

Merge semantics — JSON Merge Patch (RFC 7396, `nlohmann::json::merge_patch`): objects are merged, arrays are replaced wholesale, `null` removes an entry.

## Classes in `rules/mm6.json` (M7)

The first part of the model that holds real values: the skills, classes and steps of statistics of the exe (03), read by `rules::loadCharacterRules` (`src/rules/classes.h`).

- `skills`: an array of `{key, originalIndex, category, nameText}`, the row of SKILLDES.TXT with the name and description, the category (weapon, armor, magic, misc) and the name of the skill in the character window (GLOBAL.TXT); the 31 skills in the order of SKILLDES.TXT. A skill may add `classPoints`: `{to: hitPoints | spellPoints, byMastery: [Basic, Expert, Master]}`, its level × the points of the class a level at its tier × the factor of its mastery (Bodybuilding and Meditation, 08).
- `classes`: an array, in the order of the exe and of Class.txt (whose row of tier t of class i is 1 + 3i + t), of `{key, tiers, hitPoints, spellPoints, startStatistics, skills}`; `hitPoints` and `spellPoints` are `{base, perLevel: [tier 0, 1, 2]}`, `spellPoints.statistics` the statistics whose effects give SP (none for a Knight, both Intellect and Personality for a Druid, measured in the original, 08); `skills` maps a skill to `start`, `offered` (may be picked at the creation of the party) or `learned` (in the game only), and a skill not named is one the class never has.
- `statisticEffects`: `[from, effect]` steps, highest first, the last from 0.
- A skill may also have `attack`, `damage` and `armorClass`, each `[Basic, Expert, Master]`: per level, what its weapon in hand adds to attack and damage, and what a worn item or a weapon in hand of it adds to armor class; `ignoresMight` (Might adds nothing to its damage: Bow, Blaster) and `shoots` (its weapon in hand shoots in place of the bow: Blaster). The equip stat and skill group of an item come from ITEMS.TXT.
- `conditions`: in the order of saves, `{key, statisticPercents}`; `conditionPriority`: their keys, the main first; `conditionsUnable`: the keys of those under which a character cannot act (skipped by Tab, 08). `characterLimits`: `minimumDamage`, `minimumArmorClass`, `minimumSpellPoints`, `twoHandedExtraDice` (08); a bound not given does not bound. `itemBonuses`: `standard`, the target of each row of `STDITEMS.TXT` in order (a statistic, `hitPoints`, `spellPoints`, `armorClass`, `fire`, `electricity`, `cold`, `poison`; the item gives the amount), and `special`, by the row number of `SPCITEMS.TXT` from 1, what it adds (`{"level": 5}`; also `level` and `magic`); rows not given add nothing to the window (08). `trade`: `merchant` (`base`, `perLevel` by mastery, percent), `bonusValuePerStrength`, `sale` (`multiplierAdd`, `generalStoreDivisor`, `minimum`); `training`: `experience`, `skillPoints` (`base`, `perLevels`); `teachers`: `expertLevel`, `expertCost` by skill key, `firstTopic` and `skills` (the skills of the teachers' topics in order) (`rules::TradeRules`, 08). `shops`: `kinds` (by the type of a house: `shelf`, `goods`, `buys` by equip stat, `general`) and `words` (a word of the designers' notes of the goods: the `equip` stats and `skills` groups of ITEMS.TXT it stands for) (`rules::ShopRules`, 08).
- `rules::Character` (`src/rules/character.h`) holds a character as a save does (`importCharacter`); `rules::collectEffects` gives what the character window shows (08).

HP = `hitPoints.base` + `hitPoints.perLevel[tier]` × (level + the effect of Endurance); SP the same with the sum of the effects of `spellPoints.statistics` (08). Items, spells and conditions do not enter yet. In the `mm6` profile a class that has a skill can take it to Master (the caps above); this, and the trainers, are the next part.

## Layers

1. The player's original data — names and descriptions of skills and classes.
2. `mm6.json` — the original mechanics (including per-class skill availability hardcoded in the exe — **verify**).
3. The layers of the enhanced features picked — on top of `mm6` (ADR-0016).
4. `rules/user/*.json` — local tweaks and mods, in alphabetical order.

Loader (`rules::loadRuleset`, `src/rules/ruleset.h`, M7): `extends` chain → merge patch → `rules/user/*.json` in the order of their names → hash (FNV-1a, 64 bits) of the canonical JSON (keys sorted, no spaces) → each part read and checked; the merged `profile` must be the one asked for.

## Validation (error = load failure with the path to the field)

- all keys in `caps` and `trainers` exist (skill, class, map);
- the cap does not decrease across tiers;
- every reachable mastery has a `MasteryDef`;
- every reachable mastery above Basic has a trainer;
- `minSkillLevel` increases across tiers and is ≤ `maxSkillLevel`.

## Saves

Store the features picked and `hash`; character skills are stored by text keys. A different hash → warning, mastery is cut down to the current cap with gold refunded; changing the features is forbidden.

## Open questions

- Grandmaster effects: take them from MM7 or calibrate for MM6 (Blaster, some spells have no counterparts).
- Do we need GM parameters for every spell (`SpellDef` with per-mastery parameters)?
- GM trainers: new NPCs or existing masters with a condition.
- Whether to scale up late-game monsters in enhanced.
