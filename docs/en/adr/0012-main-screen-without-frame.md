# ADR-0012. The main screen without the original's frame

- **Status:** accepted
- **Date:** 2026-11-22
- **Refines:** ADR-0004 (overlay UI) for the main screen

## Context

ADR-0004 keeps the layout of the original's panels over the full-screen world. On the main screen that layout is the marble frame of a 640×480 game: a panel of portraits at the bottom, a column on the right with the minimap in an arch, two windows for hirelings that are empty until someone is hired, the party's spells, two rows of buttons, food and gold, and the sky behind the arch for the time of day. Drawn over a full-screen world it hides much of the view, and some of it the new world already shows (the time of day in the sky; Fly and Feather Fall in the view itself).

## Decision

The main screen keeps the original's contents but not its frame: every element is drawn on its own over the world, at a default place (`06-ui-overlay.md`, "Main screen"), and the player can move and set up each of them. The frame is not drawn. The time of day indicator is dropped, because the world shows it. The other windows (character, spellbook, map, house and so on) keep the original's layout as in ADR-0004.

## Consequences

- More of the world is visible, and an element that has nothing to show (hirelings, spells) takes no room.
- The UI framework needs elements that can be placed by the player: a layout per element, saved with the settings, and a way to restore the defaults.
- The contents stay those of the original, so nothing of the game is lost; only where it is shown changes.
- Details: `06-ui-overlay.md`.
