# Changelog

All notable changes of mm6r. Versions follow `docs/en/release.md`: before 1.0,
`0.<milestone>.<patch>`.

## 0.9.0-beta.2 — 2026-12-21

The second beta inside milestone M9: water of our own, fixes from playing
the game from its start. Windows only.

### Our own

- The sea's surface is waves of every length, worked out on the GPU (FFT);
  the sun glitters on the water, mirrored by its ripples, nothing drawn.
- A river's ripples run across its current; less foam on a calm sea.
- Rocks in the sea are sunk into it, their painted surf taken out; ships and
  buoys sit in the water by their rounded bottom.
- A fountain's falling water is drawn as water, with ripples and foam where
  it meets its pool.
- The book of the map rings the buildings the party has been in.
- No dark lines along the folds of the terrain in the sun's shadow.

### Fixes

- Indoors, the walls and the ceiling are those of the sector the party is
  over, where sectors lie through one another; a monster no longer pushes the
  party through a wall.
- Monsters slide down steep terrain as the party does instead of walking up
  it.
- Dungeons shown on the map, houses by map, the general store, seams of the
  terrain.

### For checking

- The save keeps a log of the party's actions (inside the `.mm6`), so that a
  problem found while playing can be traced back from the save.

### Known limits

- Windows only; Linux and macOS packages come with 1.0 (M14).
- No main menu settings window or key binding window yet (M9, M10).
- The whole game has not been played through yet: differences from the
  original are expected and welcome as issues.

### Install

Unpack the zip into the folder of an installed copy of the original game
(next to `MM6.exe`) and run `mm6r.exe`. Nothing of the original is in the zip:
mm6r reads the player's copy.

## 0.9.0-beta.1 — 2026-12-19

The first public build: a beta inside milestone M9. The whole game is played
in the original's rules from the player's own copy; graphics are the
original's for now, with our own sky, water, light and weather around them.
Windows only.

### Playing

- A new game from the party creation screen, or the original's saves played
  on; saves written in the original's format, loaded by both games.
- Every outdoor and indoor map of the game: walking, flying, water walking,
  boats and coaches, map exits, Town Portal and Lloyd's Beacon.
- Events, NPCs, houses, shops, guilds, temples, trainers, taverns, quests and
  the story to its end, read from the player's data.
- Characters, skills, items, the character window, books, the inventory, the
  quest log and autonotes as in the original.
- Combat in real time and turn by turn, monsters and their AI, all spells,
  traps, conditions and resting.
- Sounds of the game, its music from the Music folder.

### Our own

- Sky with the sun, the moon in its phase, the stars and clouds; the light of
  the sun and the moon, shadows outdoors.
- Natural weather: clouds, rain, fog in the mornings and evenings, the quest
  snow kept as the game's script has it.
- Water of our own: waves with the wind, mirroring the shores and the sky,
  rivers flowing to the sea, foam by the shore.
- Smoothed world textures; faster turn-based rounds.
- Settings in `mm6.ini` beside the game.

### Known limits

- Windows only; Linux and macOS packages come with 1.0 (M14).
- No main menu settings window or key binding window yet (M9, M10).
- The whole game has not been played through yet: differences from the
  original are expected and welcome as issues.

### Install

Unpack the zip into the folder of an installed copy of the original game
(next to `MM6.exe`) and run `mm6r.exe`. Nothing of the original is in the zip:
mm6r reads the player's copy.
