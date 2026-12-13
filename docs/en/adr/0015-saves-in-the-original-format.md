# ADR-0015. Saves in the original's format

- **Status:** accepted
- **Date:** 2026-12-13
- **Supersedes:** in ADR-0010, "export is an open question" and "our own save format stays the primary one", for the classic mode

## Context

ADR-0010 made the import of the original's saves a goal and left the export to M9, our own format being the primary one. At the start of M9 the user decided: the saves are to be compatible. mm6r already lists and loads the original's saves, its state follows their structures, and the parsers keep the fields they do not read.

Looked at on 27 saves of the original: the container is always the same (one directory `chapter`, the entries one after another with no gaps, the states of all 67 maps in each, visited or not), so that a writer of it can be checked byte by byte.

## Decision

- **In the classic mode (profile `mm6`) mm6r saves as the original does**: `.mm6` files that both the original and mm6r load. There is no second format of our own for this mode.
- They are in the original's place, the game folder's `Saves`, under its names (`save000.mm6` ..., `AutoSave.MM6`), in one list with the original's.
- What mm6r does not interpret is written as it was read. For a party begun in mm6r, which has no save to take it from, it is what the original writes for a new game.
- What of the player's the original has no place for (the houses visited, the attack spells) goes into one more file of the archive, `mm6r.json`, which the original passes over (amended 2026-12-13 at the user's decision).
- What else it has no place for (the ways monsters look for, the state of the random numbers) is not saved; it is made anew on loading.
- A save is written to a file beside it and put in its place only when whole: a failure never spoils the save that was there.
- The enhanced mode has no compatibility in either direction, as before (ADR-0010); its format is decided together with that mode.

## Consequences

- Each structure of a save has a writer beside its parser and a round-trip test (read → write → the same bytes) over the local corpus of saves.
- A save of mm6r has to be loaded in the original itself before the task is done: the round trip shows that we lose nothing, not that the original agrees with what we changed.
- New state in `game` needs a place in the original's structures or in `mm6r.json`, or is such as can be made anew.
- No format versions and migrations in the classic mode: the format is the original's and does not change.
