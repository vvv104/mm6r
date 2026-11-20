# ADR-0008. Own code only

- **Status:** accepted
- **Date:** 2026-11-20
- **Supersedes:** the permission to borrow OpenEnroth code (ADR-0001, ADR-0006, `11-coding-standards.md`)

## Context

Open projects around MM6–8 (OpenEnroth and others) contain ready-made parser and mechanics code. Copying saves time but drags in someone else's architecture, style and copyright obligations.

## Decision

We do not copy or adapt code from other projects. We write all code ourselves — based on knowledge of the formats and the architecture. Open format descriptions, documentation and the behavior of other implementations may be studied as a source of knowledge; the source of knowledge is cited in the parser's comment.

OpenEnroth in particular may be consulted for ideas — how it solves a problem, what a format field means, how a mechanic behaves — but its code is never taken: no copying, no adapting, no line-by-line translation. We write our own implementation of the idea.

## Consequences

- Code is uniform in style and architecture; the project has a single copyright.
- More work on parsers and mechanics; offset by tests on synthetic fixtures and corpus tests.
