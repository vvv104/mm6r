# ADR-0013. Mechanics read from the exe

- **Status:** accepted
- **Date:** 2026-11-26
- **Extends:** ADR-0008 (own code only), `01-scope-and-legal.md` (mechanics hardcoded in the exe)

## Context

Mechanics that are not in the data (prices, mastery requirements, formulas) were found by measuring the original at a few points and fitting a rule through them. A few points do not tell rules apart that agree near them and differ elsewhere (sin x and x near zero): a rounding, a threshold or a cap stays unseen, and the rule in `rules/mm6.json` is a guess that fits.

## Decision

The mechanics of the original are read from the player's `MM6.exe` with a disassembler and decompiler (Ghidra), on the developer's machine, outside the repository. The reference is version 1.2, the official patch the measurements and the saves were made with (1.0 of the disc differs: the priority of conditions, a bug in Mace damage); what the GrayFace patch changes in memory is not read, as it can be switched off:

- Only **facts** come out of it: numbers, tables, the rule a formula follows with its roundings, thresholds and caps, written in our own words in `rules/mm6.json` and in the documents (03, 04, 08).
- **Never into the repository:** disassembly or decompiled listings, their line-by-line translation into our code, addresses of functions, Ghidra projects. Our code implements the rule as we write it (ADR-0008).
- Every fact read from the exe is **checked by a measurement** in the original at a point where the candidate rules differ, not where they agree.
- What the exe does that we cannot read with certainty goes into `open-questions.md`, as before.

## Consequences

- Rules in `rules/mm6.json` are the original's, not a fit through a few points; the ones measured so far are checked against the exe.
- Measurements become checks of a reading, chosen where a misreading would show.
- Reading the exe takes time at first (no symbols); a function found leads to its neighbours.
