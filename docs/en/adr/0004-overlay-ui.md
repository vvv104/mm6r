# ADR-0004. Overlay UI

- **Status:** accepted; the main screen refined by ADR-0012
- **Date:** 2026-11-20

## Context

The original interface is designed for 640×480 and its frame takes up most of the screen. Options: 4:3 with borders, a layout stretched to 16:9, an overlay on top of a fullscreen world.

## Decision

The world is fullscreen; the original's windows and panels, with the same layout and contents, are drawn semi-transparent on top of the world, with UI scaling and anchors for any aspect ratio.

## Consequences

- Maximum visible world, which matters for the new graphics.
- We need our own panel graphics designed for transparency and scaling; background blur under panels.
- Original interface elements as a fallback look worse than in the other options — acceptable until M10.
- Details: `06-ui-overlay.md`.
