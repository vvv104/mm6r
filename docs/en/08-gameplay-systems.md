# 08. Gameplay systems

> The reference for behavior is the original MM6. If a behavior is unknown, we consult public descriptions and OpenEnroth (MM7, similar mechanics) as a source of knowledge, without copying code (ADR-0008), and record the difference in `open-questions.md`. All formulas live in `rules` or in a separate `src/game/formulas/*.cpp` with tests and a reference to the source.

## World state (`game::World`)

- Current map: static part (from ODM/BLV) + delta (DDM/DLV) + our changes.
- Visited maps keep their deltas in the save.
- Global: party, time, quest bits, auto-notes, reputation, event variables.

## Party and characters

- 4 characters: class + tier, race is not used in MM6 (**verify**), attributes (Might, Intellect, Personality, Endurance, Accuracy, Speed, Luck), HP/SP, age, level, experience, skill points, skills, conditions, resistances, inventory (14×9 grid — **verify**), equipment.
- Active character selection, readiness (recovery) after an action.

## Movement and collisions

- The party is a cylinder (radius, height from the original). Gravity, jumping, falling with damage, flight (Fly), walking on water (Water Walk).
- Collisions of spheres/cylinders against BSP/BLV faces; steps, slopes.
- Turning, looking up/down, running/walking as in the original; mouse look is an option.

## Combat

- **Real-time** and **turn-based mode** (toggled by a key, as in the original).
- Melee/ranged attack, hit chance, weapon damage + skill bonuses (`collectEffects`), armor, resistances, critical hits and special item properties.
- Turn-based: queue by speed/readiness, movement limit per turn.

## Monsters and AI

- Types from `monsters.txt` + `dmonlist.bin`: attributes, attacks, spells, resistances, behavior (aggressive, cowardly, keeps distance), groups and spawns.
- States: standing, wandering, pursuing, attacking, fleeing, dead.
- Faction relations (`hostile.txt`), reputation affects NPCs.
- Pathfinding: outdoors — the terrain grid; in dungeons — the sector/portal graph.

## Magic

- 9 schools, spells from `spells.txt`: SP cost, recovery time, effect by mastery (Basic/Expert/Master, in enhanced — Grandmaster).
- Effects: projectiles (objects from `dobjlist.bin`), party buffs, character buffs, healing, conditions, teleport (Town Portal, Lloyd's Beacon), utility (Wizard Eye, Torch Light).
- Each spell is an entry in the effects table + a small function in `src/game/spells/`.

## Events and scripts

- EVT interpreter (`game::EventVM`): steps, conditions, jumps, variables, UI calls (messages, questions, choices), world changes (doors, faces, items, monsters), quest bits, gold, experience, teleport between maps.
- Determinism and tracing: in debug mode every event step can be logged.
- Unknown opcodes: warning in the log + skip; a test catches them across the whole map corpus.

## NPCs, houses, trade

- NPCs: portraits, professions, topics, news (`npcdata`, `npctopic`, `npctext`, `npcnews`).
- Houses (`2devents.txt`): shops (buy/sell/repair/identify), guilds (spells, membership), trainers (skills, mastery, `Ruleset::canTrain` check), temples, taverns (rest, food), banks, stables/ships (travel between towns costing days), training halls (level for experience and gold), class promotion (quests).

## Time

- Game hours, days, months; rest, sleep, food; day/night cycle; shop resets and respawns on a schedule (**verify** the periods).

## Saves

- Our own format: zstd-compressed binary with a version and sections (party, time, global variables, map deltas, PRNG, rules profile and hash).
- Autosave on map transitions, quick save/load.
- Compatibility: format version + migrations.
- Original saves (`.mm6`): imported into our state in the classic mode only (`mm6` profile); the enhanced mode has no compatibility with original saves in either direction (ADR-0010). The state model follows the original structures where possible; export back to the original is decided in M9.

## Sound and video

- Sounds from `audio.snd` by id (`dsounds.bin`), 3D positioning, per-map music.
- Music. The disc version plays CD-audio tracks 2–16 of disc 2 (track 1 is data) through the Miles Sound System (`AIL_redbook_track_info` / `AIL_redbook_play`, 1-based CD track numbers). The engine plays them from files named by track number (`Music/<N>.wav|mp3`, the layout the GrayFace patch also uses). Track selection, observed in `mm6.exe` 1.0:
  - a map plays its "Redbook Track" from `MapStats.txt`;
  - track 2 → random 2–4, track 7 → random 7–9, track 14 → random 14–15 (hard-coded in the exe; goes to `rules/mm6.json` as a mechanics fact);
  - track 13 plays on the title screen before a game is started or loaded (checked in the reference run);
  - track 10 plays during the new game introduction, before party creation (checked in the reference run); the map `zarena` uses it too.
- Smacker videos from `anims/*.vid` via libsmacker with scaling.
