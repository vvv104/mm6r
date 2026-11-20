# ADR-0003. Content from the player's copy, our own graphics

- **Status:** accepted
- **Date:** 2026-11-20

## Decision

Story, maps, texts, tables and mechanics are read at runtime from the player's original MM6 data. The distribution contains only the engine (GPL-3.0), the rules (`rules/*.json`, without texts) and our own art pack. Original data and anything extracted from it never get into the repositories.

## Consequences

- The player needs a copy of MM6.
- Fallback to the original graphics until the art is ready.
- A CI check for the absence of original data; tests with data are optional.
- Details: `01-scope-and-legal.md`.
