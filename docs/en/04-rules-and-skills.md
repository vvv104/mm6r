# 04. Rules, skills and classes

## Goal

All skill and class rules are data. The engine knows only **effect types**; levels, caps, prices and numbers come from `rules/*.json`.

- Profile **`mm6`** — the original mechanics: mastery Basic / Expert / Master; a class either can learn a skill up to Master or cannot learn it at all.
- Profile **`enhanced`** — adds Grandmaster and a mastery cap for every "class × skill" pair, taking the promotion tier into account; adds Grandmaster trainers.
- The profile is chosen when the party is created, stored in the save, and cannot be changed mid-game.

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

JSON + JSON Schema (`rules/schema/`). Objects are addressed by text keys; numeric ids are assigned by the loader.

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

## Layers

1. The player's original data — names and descriptions of skills and classes.
2. `mm6.json` — the original mechanics (including per-class skill availability hardcoded in the exe — **verify**).
3. `enhanced.json` — on top of `mm6`.
4. `rules/user/*.json` — local tweaks and mods, in alphabetical order.

Loader: `extends` chain → merge patch → schema validation → building structures → hash of the canonical JSON.

## Validation (error = load failure with the path to the field)

- all keys in `caps` and `trainers` exist (skill, class, map);
- the cap does not decrease across tiers;
- every reachable mastery has a `MasteryDef`;
- every reachable mastery above Basic has a trainer;
- `minSkillLevel` increases across tiers and is ≤ `maxSkillLevel`.

## Saves

Store `profile` and `hash`; character skills are stored by text keys. A different hash → warning, mastery is cut down to the current cap with gold refunded; changing `profile` is forbidden.

## Open questions

- Grandmaster effects: take them from MM7 or calibrate for MM6 (Blaster, some spells have no counterparts).
- Do we need GM parameters for every spell (`SpellDef` with per-mastery parameters)?
- GM trainers: new NPCs or existing masters with a condition.
- Whether to scale up late-game monsters in enhanced.
