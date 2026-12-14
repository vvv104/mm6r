# ADR-0005. Rules as data, mm6 and enhanced profiles

- **Status:** accepted; the single `enhanced` profile superseded by ADR-0016
- **Date:** 2026-11-20

## Decision

Skills, mastery, per-class caps, prices, effects and teachers are described in `rules/*.json` with layers (`mm6` → `enhanced` → user) and JSON Merge Patch semantics. The engine knows only effect types. The profile is chosen at party creation and stored in the save together with the rules hash.

## Consequences

- Grandmaster and caps are a data edit, not a code change.
- Rules mods without rebuilding.
- We need a schema, a validator and save migration when the hash changes.
- Details: `04-rules-and-skills.md`.
