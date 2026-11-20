# ADR-0001. Own engine instead of an OpenEnroth fork

- **Status:** accepted
- **Date:** 2026-11-20

## Context

OpenEnroth is an open reimplementation of the MM6–8 engine (C++, GPL-3.0), but only MM7 is playable in it; MM6 support is planned. The project's goals are MM6, a modern renderer, 3D models instead of sprites, an overlay UI, and the enhanced rules mode.

## Decision

We write our own engine for MM6 with an architecture designed for the new renderer and rules-as-data from day one. We do not borrow code from OpenEnroth: all code is our own (ADR-0008); knowledge of formats and behavior comes from open descriptions and observations.

## Consequences

- Pro: architecture tailored to our goals, no legacy.
- Con: we reproduce combat, AI, events and mechanics ourselves; more work before a playable version (milestones M5–M9).
- Commitment: compare behavior against the original and OpenEnroth, record discrepancies.
