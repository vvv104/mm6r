# 08. Gameplay systems

> The reference for behavior is the original MM6. If a behavior is unknown, we consult public descriptions and OpenEnroth (MM7, similar mechanics) as a source of knowledge, without copying code (ADR-0008), and record the difference in `open-questions.md`. All formulas live in `rules` or in a separate `src/game/formulas/*.cpp` with tests and a reference to the source.

## World state (`game::World`)

- Current map: static part (from ODM/BLV) + delta (DDM/DLV) + our changes.
- Visited maps keep their deltas in the save.
- Global: party, time, quest bits, auto-notes, reputation, event variables.
- State in M5 (`game/world.h`): `game::World` holds the current map — its static part and initial state, read by `data::loadOutdoorMap` / `data::loadIndoorMap` through a `game::MapSource` (`game::LodMapSource` over `games.lod`; a fake one in tests) — and the party's placement: the position of its feet in map units and its yaw in radians, 0 along +x (east), counter-clockwise. `World::enter(file, placement)` loads a `*.odm` or a `*.blv` by the extension of the file name, as `MapStats.txt` names the maps.
- One step of the world (`game::World::step`, M5) moves the game's clock on (M6), the doors, then the party by the player's input (`game::stepParty`), then takes it over an edge into the next map; the world keeps the party as a moving body, put at rest wherever it enters a map. A new game starts on the map and at the hour of `newGame` in `rules/mm6.json` (`rules::NewGame`), the party at the map's "Party Start" decoration.
- Outdoor maps form a grid named `out<column><row>.odm`: columns a–e from west to east, rows 1–3 from north to south (the names of the 15 maps; New Sorpigal `oute3` borders Castle Ironfist `outd3` to the west and the Misty Islands `oute2` to the north, as the original's roads and boats go). Maps are left in three ways, each taking its own number of days: on foot across the edge (5 days to a neighbour, per published walkthroughs), by coach from the stables and by boat from the docks (houses with a schedule by weekday; M6). On foot the party walks a square of ±22 528 units around the middle of the map, smaller than the terrain (±32 768), which goes on beyond it; a party that steps past it enters the neighbour on that side, across a corner the diagonal one, and appears 12 units inside the opposite edge, the other coordinate and the facing kept (`World::crossEdge`; `travel` in `rules/mm6.json`, `rules::Travel`). Measured in the original with saves at the west edge of New Sorpigal (x −22 528), on arrival in Castle Ironfist (x +22 516), at its east edge on the way back (x +22 528) and back in New Sorpigal (x −22 516), y kept within a few units. The original stops the party at the edge and asks whether to travel to the named map (the days it takes are M6); mm6r goes on at once for now. It is held inside at the border of the world and over water: the sea between maps cannot be walked, not even with Water Walk, which ends before the journey does.

## Party and characters

- 4 characters: class + tier, race is not used in MM6 (**verify**), attributes (Might, Intellect, Personality, Endurance, Accuracy, Speed, Luck), HP/SP, age, level, experience, skill points, skills, conditions, resistances, inventory (14×9 grid — **verify**), equipment.
- Active character selection, readiness (recovery) after an action.

## Movement and collisions

- The party is a cylinder (radius, height from the original). Gravity, jumping, falling with damage, flight (Fly), walking on water (Water Walk).
- Collisions of spheres/cylinders against BSP/BLV faces; steps, slopes.
- State in M5 (`game/collision.h`): the party is an upright cylinder (radius, height) that walks up steps of at most a step height; all four are in `rules/mm6.json` (`movement`), placeholders until measured. A `game::Collider` holds the faces of a map — of its models outdoors, of its rooms indoors (portals left out, doors where the map starts them, `data::startingVertexPositions`) — and its decorations: faces whose normal is within 45° of up are floors, those within 45° of down ceilings, the rest walls; decorations with a radius in `ddeclist.bin` (trees, columns) and the monsters and people of the map (by the radius and height of their records in the `*.ddm`, standing on the terrain where they are stored under it; they stay where the map starts them until monsters move, M8) are upright cylinders; invisible faces block like the others (they include invisible walls). Walls and cylinders push the party out sideways, so it slides along them; a ceiling stops a jump at the party's head, and the party does not walk into a passage lower than itself; the ground under it is the highest of the terrain and the floors no higher than a step above its feet, so it stands on bridges and porches; indoors the ground is the floors alone, and outside the rooms the party keeps its height. On the terrain it cannot walk up a triangle steeper than the maximum slope, nor up any rise higher than a step. Walking, it stops at the edge of water as at an invisible wall; a jump gets it onto the water, where it walks on and from where it can walk back ashore. In the original the party then takes damage as if drowning until it leaves the water (with the characters, M7), and Water Walk lifts the barrier (with magic, M8); short stretches of sea between islands used to be crossed this way. `game::stepParty` takes these surroundings as two functions (the ground under a point, the push out of walls), so the viewer and `game::World` give it the same collider.
- Doors in M5 (`game/doors.h`): every door of a `*.dlv` moves its vertices along its direction, from its offsets (closed: they equal the stored vertices of the `*.blv`, checked on every door of Goblinwatch) by up to its move length (open); the faces it lists move with them, the door and its frame (each listed once per vertex the door moves). A face only partly moved shrinks or stretches, so its texture is mapped by its plane rather than by its stored vertices: on the leaf of the door (attribute 0x00040000: set on 500 such faces of all the indoor maps, the sliding leaves of the coded gate of Goblinwatch among them, and on none of their frames; 0x02000000, which only some leaves have, is not it) the texture moves with the door, which then seems to slide into the wall or the ceiling; on the frame it stays where it was, so nothing stretches (`game::Doors::textureShifts`, `assets::TextureShift`). Faces whose every vertex moves keep their texture as stored. A door opens at its open speed and closes at its close speed, taken as units per second; a door that starts in state 2 starts open. `game::Doors` keeps the vertices of the map as they are; the collider and the drawn mesh follow them while doors move. The map's events open doors (M6): Space clicks the face in the middle of the view within reach (`game::faceAlongRay`), and if it is clickable its event runs (`World::act`); SetDoorState names a door by its id in the `*.dlv` and closes it (0), opens it (1) or turns it the other way (2), as the scripts suggest (plain doors use 1, levers and switches 2, the coded gate of Goblinwatch opens some leaves with 1 and closes others with 0; to check in the original). Jump is X, as in the original.
- Turning, looking up/down, running/walking as in the original; mouse look is an option.
- State in M5 (`game/party_motion.h`): `game::stepParty` advances the party by one simulation step: it turns, walks and strafes (diagonal input is not faster), jumps from the ground, falls under gravity when the ground drops away faster than a 45° slope, and lands on the ground, returning the speed it landed at (fall damage comes with the characters, M7). The ground is a function of the position: on outdoor maps the terrain (`game::terrainHeight`, on the same two triangles per cell as the drawn terrain, split from the north-west corner); the floors of models and of indoor maps come from the collider below. The numbers are mechanics facts of the exe and live in `rules/mm6.json` (`movement`, read by `rules::loadMovement`): the speed and the turn rate measured on the original (a key held for 1 s moved the party 776 units; 0.5 s turned it 90°), the eye height measured in M3–M4 (160); gravity and the jump speed are placeholders until measured. This motion is the natural one, meant for the new mode: going up a slope the party keeps to the ground and does not fly off at the crest, and it walks down slopes up to 45° without hops. The original instead throws the party on along the slope where an ascent ends and makes it fall and hit the ground again and again on a descent; the mm6 mode is to reproduce that (M9).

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
- The VM in M6 (`game/event_vm.h`): `EventVM::start` runs the records of one event of a map script (`data::EvtScript`) in file order until Exit, the end of the event or a question to the player; `answer` goes on after the question. It runs the control flow itself: GoTo, Compare and CheckSkill jump to a step when their test holds, RandomGoTo to one of its non-zero steps; Question shows a text and waits for the player to type an answer, and a right one (either of two strings, such as a password in capitals and in small letters) jumps to its step. A jump goes to the first record of the event with that step number; a jump to a step the event lacks ends it. The records that only describe the event (Hint, MazeInfo, OnLoadMap, OnLongTimer, SetTimer) are skipped when it runs. Variables, skills, the chosen character and chance belong to the game: the VM asks its `EventHost` (`compare`, `change` for Add, Subtract and Set, `hasSkill`, `choosePlayer`, `random`), and hands it every other record (`perform`) — doors, textures, messages, monsters, items, travel. A run stops after 10 000 records, which no script of MM6 needs; a trace callback sees every record run.
- Triggers in M6 (`game/world.h`): entering a map loads its script (`MapSource::script`: `<name>.evt` and `<name>.str` of icons.lod) and runs the events that hold OnLoadMap. Clicking runs the event of what the ray from the eye meets first within reach (`game/picking.h`): a clickable face of an indoor map or of a building, or a decoration with an event; walls and decorations without one stop the ray. Pointing shows the text of the event's Hint record (`World::hint`, shown by the game for the middle of the view); on the door of a house the Hint holds the low byte of the house's number, and its hint is the house's name in `2DEvents.txt` (with the houses). Stepping onto a face marked to run its event when stepped on runs it once, again only after stepping off; arriving on one does not. The world acts on SetDoorState and shows StatusText and ShowMessage (`World::takeMessages`); until the party has characters and variables (M7) every Compare and CheckSkill fails, changes are dropped and a question is answered wrong.
- Unknown opcodes: warning in the log + skip; a test catches them across the whole map corpus.

## NPCs, houses, trade

- NPCs: portraits, professions, topics, news (`npcdata`, `npctopic`, `npctext`, `npcnews`).
- Houses (`2devents.txt`): shops (buy/sell/repair/identify), guilds (spells, membership), trainers (skills, mastery, `Ruleset::canTrain` check), temples, taverns (rest, food), banks, stables/ships (travel between towns costing days), training halls (level for experience and gold), class promotion (quests).

## Time

- Game hours, days, months; rest, sleep, food; day/night cycle; shop resets and respawns on a schedule (**verify** the periods).
- The pace of the clock, measured in the original (M6): with the pointer over the sky, the time in the message line goes on by a minute every 2.000 real seconds (59 changes in 120 s sampled every 100 ms: 1 998–2 001 ms each), so the game's time runs 30 times as fast as real time. The clock in a save (`party.bin`, 03) counts 256 to a game minute, 128 to a real second: between saves taken before and after walking from New Sorpigal to Castle Ironfist and back it grew by 7 202.4 and 7 202.5 minutes — the 5 days of the journey and the minutes walked. It counts from midnight of 1 January: a save made at once after a new game started holds 540.2 minutes, 9:00 as the screen showed (`newGame.hour`). The Load screen shows another time than the clock (9:23pm for a save whose clock says 21:33, which the sky confirmed after loading); what it shows is open.
- The game's clock in M6 (`game/game_clock.h`): `World` keeps a `GameClock` counting as saves do, 256 ticks to a game minute from midnight of 1 January, and every step moves it on at the pace of `clock` in `rules/mm6.json` (`rules::Clock`, 30 game seconds to a real second); a new game sets it to `newGame.hour` of the first day, and the sky and the light of outdoor maps follow its hour.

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
