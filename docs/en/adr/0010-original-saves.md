# ADR-0010. Saves of the original game

- **Status:** accepted; the export and the format of the classic mode's saves decided in ADR-0015
- **Date:** 2026-11-20
- **Supersedes:** "import support is an optional task (M9+)" in `03-data-formats.md`

## Context

A player should be able to continue a game started in the original MM6. The original save (`.mm6`) is a LOD archive with directory `chapter`, the same layout as `new.lod` that the game keeps while running: `party.bin`, `clock.bin`, `header.bin`, `npcdata.bin`, `overlay.bin`, the states of visited maps (`*.dlv`, `*.ddm`) and a screenshot (`image.pcx`). The GrayFace patch states that its saves stay compatible with the unpatched game in both directions, so the format does not depend on the exe version.

Two directions differ a lot in cost:

1. **Import** (original → mm6r): parse the structures and map them to our state; fields we do not understand can be skipped.
2. **Export** (mm6r → original): every byte the original expects must be produced, including fields whose meaning is unknown, and our whole world state must map back to the original structures exactly. Anything the original does not have (the enhanced rules profile, new content) cannot be exported.

## Decision

- **Compatibility with original saves exists only in the classic mode** (rules profile `mm6`). The enhanced mode (profile `enhanced`) extends the rules beyond what the original can represent, so it has no save compatibility in either direction: an original save does not load into an enhanced game, and enhanced saves are not exported.
- **Import of original saves is a goal** for the `mm6` rules profile. It is built part by part with the subsystems: the party in M7, time, map states, NPCs and the full load in M9.
- **Export is an open question**, decided by M9 once we know how closely our state follows the original structures. Until then we keep it possible at low cost:
  - the game state in `game` follows the original structures where there is no strong reason to differ, and every difference has a defined conversion;
  - parsers of save structures keep fields they do not interpret (as `unknownXX` or raw bytes) instead of dropping them, so a later writer can reproduce them;
  - each parser of a save structure gets a round-trip test where a writer exists (read → write → byte-identical).
- Our own save format (`08-gameplay-systems.md`) stays the primary one; importing produces our state, it does not replace our format.

## Consequences

- Saves made in the reference run (`reference-run.md`) form a local corpus for import tests; like all original data they never enter the repository.
- The model of party, map and NPC state is designed against the original structures from M5 on.
- Export, if accepted in M9, applies only to games with the `mm6` profile.
- A save records its rules profile; the load dialog shows enhanced saves as incompatible with the original, and importing an original save always starts a classic game.
