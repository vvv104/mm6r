# Coverage of the original game

State as of 2026-12-09 (branch `feat/m8`; the work on monsters hurting the party is not counted).

## 1. Purpose and method

This document compares **what the original game does** with **what mm6r does today**. It is the
list of the work left between mm6r and a game that can be played from the start to the end with
the original's behaviour.

Sources of truth, in this order:

- the original's **data tables** (`MONSTERS.TXT`, `ITEMS.TXT`, `SPCITEMS.TXT`, `USEITEMS.TXT`,
  `Spells.txt`, `MapStats.txt`, `2DEvents.txt`, `dobjlist.bin` and the others);
- the **map scripts** (`.evt` / `.str` of every map and `GLOBAL.EVT`), decoded with the triggers
  taken from the map geometry;
- the **exe** (MM6.exe 1.2), read where a mechanic is not in the data (ADR-0013).

Community walkthroughs and a forum thread with the game's secrets were used **only as a checklist**
of features. Every item was looked up in the data, a script or the exe; where the guide and the
data disagree, the data wins. Nothing of the guides' text is reproduced here.

Statuses:

| Status | Meaning |
| --- | --- |
| **done** | implemented and matches the original |
| **partial** | implemented, a part is missing (the table says which) |
| **differs** | implemented differently from the original (the table says how) |
| **missing** | not implemented |
| n/a | not game behaviour (advice, exploits, version differences) |

"Done by description" marks a spell where the exe and the in-game `Spells.txt` disagree and mm6r
follows the description, by the project's rule for spells.

Source kinds in the tables: **data** (a table), **script** (a map script), **exe** (code only).

## 2. Totals

Areas overlap: a dungeon row of the world audit, a walkthrough row and a forum-secret row often
point to the same script event, so the rows are not summed across areas.

| Area | Rows | done | partial | differs | missing | n/a |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Classes, skills, controls, promotion, teachers, guilds | 86 | 69 | 1 | 8 | 3 | 5 |
| Spells (99 spells) | 99 | 84 | 10 | 5 | 0 | 0 |
| Monsters, items, artifacts, potions | 159 | 44 | 64 | 2 | 47 | 2 |
| World: dungeons, obelisks, travel, shrines, circuses, resets | 45 | 19 | 23 | 0 | 3 | 0 |
| Map scripts: forum secrets | 131 | 83 | 18 | 0 | 23 | 7 |
| Walkthrough part 1 (prelude to the Monolith) | 100 | 68 | 19 | 0 | 12 | 1 |
| Walkthrough part 2 (late dungeons, endgame, quests) | 121 | 81 | 18 | 1 | 17 | 4 |

Notes on the counts:

- The 8 "differs" of the first area are key bindings, all deliberate choices recorded in
  `08-gameplay-systems.md`.
- 20 of the 84 done spells are done by description.
- Nearly all 64 partial rows of the monsters area are monster families that lack only their
  effect on the party (gap 3.1).
- Almost every partial or missing row of the world, scripts and walkthrough areas comes from the
  four unhandled script commands (gap 3.3) or from the endgame chain (gap 3.2).

## 3. The big gaps

Ranked by how much of the game each one unlocks.

### 3.1 Monsters hurting the party

- **Unlocks:** all danger in combat; every condition a monster causes; item breaking and stealing;
  the effect of armor class, Shield, Stone Skin, the Protections, Day of Protection, Mass Curse,
  Shrinking Ray, Slow and Feeblemind; the defensive item powers (3.7); party death by monsters.
- **What the original does:** melee (hit roll against armor class, the attack's dice, the
  target picked by the monster's preference column, a recovery delay on the struck character),
  missiles (arrows and lasers roll to hit and are halved by Shield and some items; every other
  missile always hits), area bursts (radius 512, every character not dead, stoned or eradicated),
  23 special attacks of `MONSTERS.TXT` column 16 (conditions, aging, SP drain, breaking, stealing),
  each with its own resistance roll, and the monster spells (missiles, Meteor Shower, Dispel
  Magic, Mass Curse, Finger of Death; Paralyze does nothing to the party).
- **Source:** data (`MONSTERS.TXT`) + exe. The exe part is fully read (scratch specification, not in
  the repository).
- **Size:** large; one system, the biggest single piece of work left. Several disputed points
  (section 5).
- **Progress:** blows, missiles and bursts hurt the party, with the halvings, Shrinking Ray's cut and
  the 23 special attacks (08); the monster spells that fly nothing, Finger of Death, the special's
  portrait animation and the preference column remain.

### 3.2 The game cannot be finished

- **Unlocks:** the end of the main quest and the final videos (the M9 acceptance needs it).
- **What is missing**, each one blocking:
  1. **Endgame:** the Hive's last event enters houses 600 and 601, which are not in `2DEvents.txt`;
     the exe plays the good or bad ending for them (videos, then a win or lose screen with the
     party, the time taken and a score). mm6r ignores a house not in the table.
  2. **Hive hooks of the exe:** the Demon Queen's death sets the quest bit that unlocks the Hive
     exit; the Reactor's death sets another bit, summons the Queen and her guards and moves the
     party, or plays the bad ending at once when nobody carries the Ritual of the Void.
  3. **House exits** (`2DEvents.txt` columns 21, 22, 24: map, quest-bit restriction, denial text):
     the High Council leads to the Oracle, the Oracle to the Control Center. No script enters the
     Control Center, so it cannot be reached.
  4. **Archibald:** carrying Tanir's Bell into the King's Library plays a video and leads to the
     house where Archibald lives (553); no script enters it, so the Ritual cannot be obtained.
  5. **Loretta's stable vote:** the exe adds a reply to each stable's dialogue while the quest bit
     is set and sets the final bit when all nine stables agreed. Without it this council vote, and
     the council's approval, cannot be won.
  6. **The Seer's "lost item" topic (45):** the exe gives back lost quest items from a table of 25
     (quest bit, item) pairs.
  7. **Weapon blows ignore monster resistances:** the Reactor is immune to everything and in the
     original dies to blasters; in mm6r any weapon kills it. How the exe treats physical
     resistance for weapons is still to be read.
- **Source:** exe (1, 2, 4, 5, 6, 7) and data (3: `2DEvents.txt`).
- **Size:** medium; six small exe hooks plus the ending screens.

### 3.3 Four map-script commands

The exe runs every script command; mm6r runs all but **SummonMonsters (19), CastSpell (21),
SummonObject (34) and SetSnow (10)**. Commands 20, 27 and 28 do nothing in the exe either, so
skipping them is correct. In reachable maps **120 events in 35 maps** use the four commands:

| Command | Events / steps | What it does in the original |
| --- | --- | --- |
| SummonMonsters | 46 / 272 | spawns a map monster (MapStats slot 1–3, variant or rolled group, count) at a point, by the map-load spawn rules |
| CastSpell | 60 / 127 | casts a spell from a point at a point or at the party: projectiles, fans, falling showers, party buffs (Bless, Meditation, Precision, Day of the Gods), Mass Curse; other spells do nothing |
| SummonObject | 12 / 45 | launches objects of `dobjlist.bin` (fireballs, flares, rock blasts, starbursts, an explosion, a sword); they have no owner and **deal no damage** |
| SetSnow | 2 / 2 | turns on the outdoor snowfall (only kind 0 is read) |

Also missing: the script compare of variable 222, **Flying** (always false in mm6r), which only
the dragon towers use.

- **Unlocks:** the six **dragon towers** shooting at a flying party; the **volcano eruption** from
  the buoy of New Sorpigal; the **bridge goblins** and the cauldron ambush there; the wells of Free
  Haven, Frozen Highlands and Kriegspire; the **Temple of Baa gong** (100 monsters) and its key
  doors; every chest, lever and floor ambush (Goblinwatch, Silver Helm Outpost, Corlagon's Estate,
  Snergle's mines and caverns, Dragoons' Keep, Lair of the Wolf, Castle Kriegspire, Castle
  Darkmoor); every spell trap (Darkmoor, Shadow Guild and its hideout, Superior Temple, Control
  Center, sewer gas, Tomb of Ethric, Agar's Laboratory, Temple of the Snake); the lava of Gharik's
  Forge; Day of the Gods from the white cube of the New World Computing room and from the Fire
  Lord's floor; the Monolith's Mass Curse; the snow of the Frozen Highlands.
- **Source:** script; the exe for the details.
- **Size:** medium. SummonMonsters reuses the map-load spawning; CastSpell reuses the M8 spell
  objects but needs spell damage to the party (the non-monster path: the spell's own formula and
  kind, no hit roll), so it comes with or after 3.1.
- `08-gameplay-systems.md` says SetSnow only sets a footstep flag; the exe draws snow. That line
  needs fixing when SetSnow is done.

### 3.4 Chest traps, Disarm Traps, Perception (done)

- **What the original does:** a chest with the trapped flag tests the selected character's Disarm
  Traps value (skill, mastery, hirelings, some items) plus a random roll against the map's trap
  level (`MapStats.txt`) × 5. On failure one of four trap bursts (fire, cold, electricity,
  poison) goes off at the chest and hurts everyone near; each character may avoid it by Perception.
- **Unlocks:** the Disarm Traps and Perception skills, the Thievery item power, the trapped chests
  of Blackshire (Kilburn's Shield), Corlagon's Estate, the obelisk treasure and many dungeons.
- **Source:** data (chest flags, `MapStats.txt`) + exe. **Size:** small to medium; needs party
  harm from bursts (3.1).

### 3.5 Potions

- **What the original does:** drinking (herbs and 25 potions: healing, SP, temporary bonuses,
  cures, the four spell potions as 6-hour buffs, the Divine potions, the seven Essences once per
  character, Rejuvenation) and mixing (the mixing table is `USEITEMS.TXT`; four kinds of failed
  mix, from damage to eradication; an empty bottle back; the potion's autonote).
- **Source:** data (the mixing table) + exe (the effects, already read). **Size:** medium.

### 3.6 Using items

- **Wands** (the attack casts the wand's spell, a charge is spent), **spell scrolls** (cast at
  Master, used up), **special items** (Deck of Fate, Magic Horseshoe, Temple Gong, Chime, Flute,
  Harp, Tanir's Bell), **blasters** in combat, and the **wizard hirelings' spells** (the Gate
  Master's Town Portal).
- **Source:** exe (+ `ITEMS.TXT`). **Size:** small to medium each.

### 3.7 Weapon and item powers

- **On hit:** the elemental extras of `SPCITEMS.TXT` (added unresisted after the weapon damage, so
  they also hurt physically immune monsters), Vampiric and Darkness healing, the Demon and Dragon
  Slayers, Carnage, Force knockback, Swiftness, and the fixed extras of Hades, Ares and Artemis.
- **Defensive:** condition immunities, Shielding, Recovery, Thievery (they wait for 3.1 and 3.4).
- **Source:** data + exe. **Size:** medium.

### 3.8 Boss stat blocks

The map's own monster record carries a full stat block (level, treasure, attacks, spell,
resistances, full HP); mm6r takes only the name and HP and the rest from `MONSTERS.TXT` by kind.
Examples: Snergle, Q (a "peasant" of level 100 with a strong spell, immune to magic), Lurch, the
Lich King, the Sentinel of VARN. **Source:** data (map records). **Size:** small.

### 3.9 Off-hand weapons

Sword Master and Dagger Expert let a character hold a weapon in the left hand; mm6r always puts a
weapon in the main hand (damage and recovery already count an off-hand weapon from a save).
**Source:** exe. **Size:** small.

### 3.10 Monthly shrines

The twelve shrine scripts work, but they rely on a "prayed this month" quest bit that no script
clears; the exe resets it monthly (where is not found yet) and fills the Seer's text with the
month and the shrine. Today a party can use the shrines once per game. **Source:** exe.
**Size:** small.

### 3.11 Smaller items

Monster fleeing by AI type and target preference; Prince Nicolai's escape on the first rest (the
trigger is not found); the spell visual over the portraits; Dark Containment (a plain missile
instead of random monster hexes and a burst); Stun's knockback; First Aid's recovery reduction; Armageddon's rocks; Meteor Shower
and Starburst deflecting off monsters; Guardian Angel's gold and destination; the script "Add
Hour 900" in Lair of the Wolf; the death check adds only base Endurance, the exe also the items'
Endurance bonus (to verify).

## 4. Per area: what is not done

### 4.1 Classes, skills, controls, promotion, teachers, guilds

Done: class tables, starting and allowed skills, HP and SP, statistic effects, every weapon,
armor and misc skill effect by mastery, Expert and Master teachers with prices and requirements,
guild membership, lessons and shelves, all six promotions.

| Item | Status | What is missing / how it differs | Source |
| --- | --- | --- | --- |
| Key bindings (quest book, attack, spellbook, quick spell, jump, run, strafe, fullscreen) | differs | the user's own layout, recorded in 08 | exe |
| Sword Master, Dagger Expert: weapon in the left hand | missing | gap 3.9 | exe |
| Disarm Traps | done | 08 | exe + data |
| Perception: avoid a trap | done | 08; mastery by the description (deviations C3) | exe |
| Perception: notice hidden treasure | missing | the exe source is not found (already an open question) | exe |
| Blaster skill | partial | the character window matches the exe; shooting is gap 3.6 | exe |

### 4.2 Spells

Done: the common pipeline (SP, recovery, failure, school and artifact bonuses, sounds), 84 spells
including every damage, area, fan, buff, hex, cure and utility spell, Town Portal, Lloyd's
Beacon, Telekinesis and Divine Intervention.

| Item | Status | What is missing / how it differs | Source |
| --- | --- | --- | --- |
| Spell visual over the portraits | partial | buff icons drawn; the per-spell animation over faces is not | exe |
| Meteor Shower, Starburst | partial | no deflection off monsters | exe |
| Shield | partial | durations done; the effect needs monster missiles (3.1) | exe |
| Stun | partial | no knockback | exe |
| Rock Blast | partial | does not hurt the party | exe |
| Guardian Angel | partial | all gold lost, fixed destination; the description says half the gold, last temple (section 5) | exe / data |
| First Aid | partial | no recovery reduction | exe |
| Mass Curse, Shrinking Ray | partial | the hex is laid; its effect needs monster blows; Shrinking Ray not drawn smaller | exe |
| Armageddon | partial | no rocks, no harm to the party | exe |
| Destroy Undead | done | only undead kinds, as the original (after this document's count) | exe + data |
| Dark Containment | differs | a plain missile; the original lays up to 8 random monster hexes and bursts | exe |
| Turn Undead, Acid Burst, Death Blossom | differs | follow the exe against the description (section 5) | exe vs data |

### 4.3 Monsters

Done: the monster table, placement and spawns, flying, wandering and pursuit, hostility, the
choice between attacks and spell, resistances and immunities against the party, loot,
experience, water monsters, turn-based acts. Missiles and spell objects fly and burst.

| Item | Status | What is missing / how it differs | Source |
| --- | --- | --- | --- |
| Melee hits on the party | missing | gap 3.1 | data + exe |
| Missiles and flying spells | partial | fly and burst; no effect on the party | data + exe |
| Meteor Shower, Dispel Magic, Mass Curse cast by monsters | missing | no object, no effect | exe |
| Special attacks (column 16) | missing | parsed only | data + exe |
| AI type: fleeing when hurt | missing | only Fear makes a monster flee | data + exe |
| Target preference (column 15) | missing | parsed only | data + exe |
| Bosses' stat blocks | differs | gap 3.8 | data |
| Physically immune monsters | partial | weapons do 0, but the unresisted elemental extra of 3.7 is missing | exe |
| 52 monster families | partial | each lacks only its effect on the party | data |

### 4.4 Items, artifacts, potions

Done: item kinds and values, weapon dice, armor class, equip slots, standard bonuses, every
stat-like special and artifact statistic, school boosts, regeneration and mana, identify,
repair, random generation, message scrolls, spellbooks, shop goods.

| Item | Status | What is missing / how it differs | Source |
| --- | --- | --- | --- |
| Elemental, vampiric, slaying, Carnage, Force, Swiftness powers | missing | gap 3.7 | data + exe |
| Condition immunities, Shielding, Recovery, Thievery | missing | gap 3.7 | data + exe |
| Artifacts with on-hit or defensive powers (Mordred, Thor, Conan, Merlin, Percival, Pellinore, Valeria, Pendragon, Hades, Ares, Artemis, Aegis) | partial / missing | statistics done; their powers wait for 3.7 | data + exe |
| Hera | differs | mm6r takes −50 Personality (exe); the `ITEMS.TXT` note says Intellect (section 5) | exe vs data |
| Wands, spell scrolls, special items, blasters | missing | gap 3.6 | exe |
| Drinking, mixing, failed mixes | missing | gap 3.5 | data + exe |

### 4.5 World: dungeons, obelisks, travel, shrines, circuses, resets

Done: obelisks and their treasure, all 36 journeys of stagecoaches and boats, circuses and their
games, area refill by `MapStats.txt`, locked doors, keys, riddles and passwords, bosses' carried
items, the Temple of the Moon altars, the Tomb of VARN, the Hive's flushing.

| Item | Status | What is missing / how it differs | Source |
| --- | --- | --- | --- |
| Spell traps, ambushes, launched objects in 22 dungeons | partial | gap 3.3 | script |
| Chest traps | done | 08; reach by the user's rule (deviations C9) | data + exe |
| Monthly shrine reset, the Seer's text | partial | gap 3.10 | exe |
| Food on journeys | missing | already an open point in 08 | exe |

### 4.6 Map scripts

Every command but the four of gap 3.3 runs (including CheckSkill). What the four commands do in
each map:

| Map | Events (trigger) | Missing in the game |
| --- | --- | --- |
| New Sorpigal | buoy; bridge plate; cauldron; tower timer | volcano eruption; 4 goblins; 40-monster ambush; dragon tower |
| Blackshire, Frozen Highlands, Free Haven, Silver Cove, Misty Islands | tower timers | the other five dragon towers |
| Frozen Highlands | map load; two wells | snowfall until the Hermit's quest; well ambushes |
| Free Haven, Kriegspire | wells | ambushes |
| Mire of the Damned | hidden plate | 20-monster ambush |
| Castle Ironfist | timer after the obelisk pads | Paralyze bolts and 8 monsters |
| Castle Alamos | pool; timer | air elementals; Fireball |
| Castle Darkmoor | plates, niches, cube faces | Toxic Cloud, Ice Blast, Ice Bolt, Fireball traps; summons until the Lich book burns; explosion and sword |
| Castle Kriegspire | four plates | 40 monsters |
| Goblinwatch | switch; chest | Fireball; starbursts and 3 shamans |
| Abandoned Temple | cages; timer | Fireballs; Sparks |
| Shadow Guild Hideout | plate | Fireball unless the key is carried |
| Hall of the Fire Lord | floor | Day of the Gods on the party |
| Snergle's Caverns, Snergle's Iron Mines | door; cabinet | dwarves; 7 monsters |
| Silver Helm Outpost, Silver Helm Stronghold | murals, wall; chest | guards |
| Shadow Guild | plates, timers | arrow, spark and rock traps; one guard |
| Dragoons' Keep | levers; timer | fighters; rats |
| Corlagon's Estate | plate | 3 ghosts |
| The Monolith | monolith | Mass Curse |
| Tomb of Ethric | timer | crossing Fireballs |
| Lair of the Wolf | plates | werewolves and wolves |
| Gharik's Forge | timers | flares and fireballs from the lava |
| Agar's Laboratory, Temple of the Snake | timers | Ice Blast |
| Control Center | plate; timer | Sparks turrets |
| Free Haven Sewer | timer | six Toxic Clouds |
| Temple of Baa | key doors; chest; gong floor; timer | 8–32 monsters each; 100 monsters; Fireball |
| Superior, Supreme Temple of Baa | chest, plates; plate | druids; Sparks and Fireball traps; 8 monsters |
| New World Computing room | white cube; map load | Day of the Gods at level 64; an object of an unknown kind |

### 4.7 Walkthrough and quests

Done: the NPC topics of `GLOBAL.EVT` (all its commands run), every promotion, the obelisks and
statuettes, the memory crystals, the Control Cube, the Superior Temple and the traitor, Castle
Kriegspire's Guardian and Curator, the Tomb of VARN codes, most secondary quests.

| Item | Status | What is missing / how it differs | Source |
| --- | --- | --- | --- |
| Endgame, Hive hooks, house exits, Archibald, stable vote, Seer topic 45 | missing | gap 3.2 | exe + data |
| Reactor killable by any weapon | differs | gap 3.2 item 7 | exe |
| Prince Nicolai's escape on the first rest | missing | the exe's trigger of the global event is not found | exe |
| "Add Hour 900" (Lair of the Wolf, the Pearl) | partial | ignored by mm6r; what the exe does is unknown | script + exe |
| Snergle's axe | partial | to check whether Snergle exists only through a summon behind his door | script |
| Item compare inside a "for each character" loop | partial | mm6r checks the whole party; the exe may check per character (not verified) | script + exe |
| Dungeon traps and ambushes along the walkthrough | partial | gap 3.3 | script |

## 5. Decisions needed

Each point gives both options; neither is chosen here.

| Point | Option A | Option B |
| --- | --- | --- |
| Monster spell damage | as the exe (1.0 and 1.2): (1 or skill)d2 + the first attack's bonus, always Fire. GrayFace's patch changes only the Fire kind | the spell's own formula and kind, as the party's spells |
| Monster second attack | adds the first attack's bonus (exe) | adds its own bonus (the table) |
| Monster target preference | as the exe, with its quirks (promoted classes never match, "male/female" compares the class) | the evident intent (class line, sex) |
| Monster Meteor Shower count | exe: 8 / 16 / 12 (Expert more than Master) | 8 / 12 / 16 as the party's spell |
| Eradication of an unconscious character | exe: not eradicated (the check reads the wrong condition) | eradicated |
| Poison protection of a broken item in one slot | exe: any broken item there protects | only the intended item |
| Essence of Personality / Essence of Luck | exe: they lower Accuracy / Speed, floor 1 | the `USEITEMS.TXT` notes: Speed / Accuracy, not below 6 |
| White + black potion | eradicates the mixer (exe and the table) | kills |
| Turn Undead duration, Acid Burst dice, Death Blossom radius | follow the exe (now) | follow `Spells.txt`, as the other spells |
| Day of the Gods, Hour of Power, Day of Protection "cast at N× skill" | N× level fed into each spell's own formula (now; far stronger at Master) | the exe's powers |
| Guardian Angel | all gold lost, a fixed place (now) | half the gold, the last temple (description) |
| Perception against traps | the raw skill byte, mastery bits included (exe: almost certain at Expert) | level × mastery |
| Obelisk rock | each later click repeats the 250,000 gold until the map refills (literal script) | once per refill |
| Dagger Master triple damage | fixed 10 % (exe, now) | chance equal to the skill (`SKILLDES.TXT`) |
| Blaster attack bonus | ×1 Expert, ×3 Master (exe, now) | ×2 Expert (`SKILLDES.TXT`) |
| Staff and Mace Master stun | none (exe and mm6r) | a stun chance (`SKILLDES.TXT`) |
| Hera's penalty | −50 Personality (exe, now) | −50 Intellect (`ITEMS.TXT` note) |

Unknowns still to read in the exe (candidates for `open-questions.md`): the house-exit rules
(restriction, denial text); how the party gets from the King's Library to Archibald; what runs
Nicolai's escape; where the monthly shrine bit is cleared; "Add Hour 900"; the object kind 36
summoned in the New World Computing room; the tail of SummonMonsters (facing, state); weapon blows
against monster resistances; the ending's messages and score; when temporary potion bonuses end.

## 6. Guides

The community guides are wrong against the data in a number of places (some monster abilities,
refill periods, guild lessons, quest conditions); a future check must take the data and the exe,
not a guide, as the reference.
