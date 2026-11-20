# ADR-0009. Languages: code, documentation, interface

- **Status:** accepted
- **Date:** 2026-11-20

## Context

The project is run by a Russian-speaking owner, but code and instructions for developers and agents are easier to keep in a single international language. The original game was released in several languages.

## Decision

- **Code** — English only: identifiers, comments, log messages, commits, PRs, `CLAUDE.md`, `README.md`.
- **Documentation** — two versions with the same structure: `docs/en/` (English) and `docs/ru/` (Russian). This is the only place where Russian is allowed. A document change is made in both versions in the same commit.
- **Game interface** — multilingual. The reference is the English version of the original: we verify data, texts and layout against it. Game texts are taken from the data of the player's copy; our own interface strings — only via keys from `lang/<language>.json`, base file `lang/en.json`.
- **Localization** (translations of our own strings, language selection, layout checks) — at the end of development, milestone M13. Until then the key infrastructure is mandatory; translations are not done.

## Consequences

- There are no interface strings in code, so later translations require no code changes.
- Fonts support Latin and Cyrillic from day one.
- Support for localized copies of the original (other encodings, string lengths) is an open question until M13.
