# ADR-0014. Cursors read from the player's exe

- **Status:** accepted
- **Date:** 2026-12-08
- **Extends:** ADR-0013 (mechanics read from the exe), `01-scope-and-legal.md` (everything of the original read from the player's copy)

## Context

While a spell waits for the monster it is cast on, the original turns the mouse pointer into a target. That picture is not in a LOD: it is a cursor among the Windows resources of `MM6.exe` (`TARGET`, beside `ARROW`). Drawing the cross ourselves under the system pointer is not the original's look, and drawing a replacement picture goes against taking the original's pictures (`06-ui-overlay.md`).

## Decision

The game reads cursors from the resources of the player's `MM6.exe` (found in the game directory, case aside) at start, as it reads the LODs: `data::readExeCursor` parses the PE resource directory (03, "Cursors of the exe") and the platform sets the picture as the system cursor (`platform::Window::setCursor`), grown by the monitor's scale.

- Read at run time from the player's copy, never stored in the repository; only its name is in the code, as a LOD entry's would be.
- Without the exe, or with a cursor it cannot read, the game keeps the system pointer and draws its own cross on it.
- Only `TARGET` is used for now; the normal pointer stays the system's.

## Consequences

- The exe is read at run time for the first time; ADR-0013's reading of mechanics on the developer's machine is unchanged.
- An install without `MM6.exe` (data copied alone) still runs, with the drawn cross.
