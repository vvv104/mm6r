# ADR-0006. GPL-3.0 license

- **Status:** accepted
- **Date:** 2026-11-20

## Decision

Engine, tools and rules code — GPL-3.0-or-later. The art pack has a separate license (tentatively CC BY-SA 4.0).

## Consequences

- The license is compatible with the open projects around MM6–8; nevertheless we do not borrow code from them (ADR-0008).
- All dependencies must be GPL-compatible (see the table in `02-architecture.md`); LGPL libraries — dynamic linking.
- Forks must remain open.
