# ADR-0016. Enhanced is a choice of features

- **Status:** accepted (the user's decision)
- **Date:** 2026-12-14
- **Supersedes:** in ADR-0005, the single `enhanced` profile

## Context

ADR-0005 planned one `enhanced` profile with all our changes of the mechanics together. Not everyone wants all of them: one wants Grandmaster, another only to play with one character.

## Decision

- There is no whole `enhanced` set. At the start of a new game the player picks any of a list of features: Grandmaster, the mastery caps by class, a party of fewer than four, training that takes its time for each level (08), and those added later.
- With none picked the game is classic (`mm6`). With at least one it is enhanced.
- The choice is made at the start of the game and kept in its save.
- An enhanced game's saves are not for the original (ADR-0010, ADR-0015), and the player is told so when picking.

## Consequences

- Each feature is its own layer over `mm6.json`, in place of one `enhanced.json`; how the files are laid out is decided in M12.
- Features must work alone and in any combination; one that needs another says so. The validator checks the combinations, not one profile.
- A save keeps the list of the features picked instead of a profile's name.
- The size of the party is a feature like the others, so picking it makes the game enhanced.
