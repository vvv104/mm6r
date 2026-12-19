# Changelog

All notable changes of mm6r. Versions follow `docs/en/release.md`: before 1.0,
`0.<milestone>.<patch>`.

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
