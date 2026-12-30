# Contributing to mm6r

Thank you for helping. mm6r has a few firm rules, because it runs on the player's own copy of
the game and must never carry the original's data. The full set is in [`CLAUDE.md`](CLAUDE.md)
and [`docs/en/`](docs/en/); this page is the part a contributor needs.

## Before you start

- **A fix** (a crash, a wrong result, a build on another system): open the pull request
  directly, with a test.
- **A change of how the game looks or behaves** (a new setting, a different screen, a key, a
  rule): open an issue first and wait for an agreement. Such decisions are the maintainer's;
  a pull request that changes them unasked may be declined even when the code is good.
- **Behaviour of the original that is unclear** goes into
  [`docs/en/open-questions.md`](docs/en/open-questions.md), not a guess in the code.

## Firm rules

1. **No original game data**, nor anything made from it: no `.lod`, `.snd`, `.vid`, `.bin`,
   `.txt` tables, `.evt`, `.str`, extracted pictures, sounds, map dumps, upscaled or redrawn
   assets. Tests that need the data read it from `MM6R_DATA_PATH` and are skipped without it.
2. **No texts, names or numbers copied by hand** from the original into the code. They are read
   from the player's data at run time. Mechanics that live only in the executable are described
   in `rules/mm6.json`, as facts without texts.
3. **Own code only.** Other projects (OpenEnroth and the like) may be read for ideas, never
   copied, adapted or translated line by line ([ADR-0008](docs/en/adr/0008-own-code-only.md)).
4. **English** in code, comments, identifiers, logs, commits and pull requests. Documents exist
   in [`docs/en/`](docs/en/) and [`docs/ru/`](docs/ru/) with the same structure; a change to one
   is made in both in the same commit ([ADR-0009](docs/en/adr/0009-languages.md)). If you do not
   write Russian, say so in the pull request and the maintainer will add it.
5. **Our own interface strings** come from `lang/<language>.json`, never from the code.
6. **An architectural change** comes with an edit of the document it changes, or a new ADR in
   `docs/en/adr/` and `docs/ru/adr/`.

## The code

- C++20, built with the CMake presets and Conan 2 (commands in [`CLAUDE.md`](CLAUDE.md)).
  Dependencies come through Conan only; no vendored third-party sources.
- **Zero warnings**, never suppressed (`/W4 /WX`, `-Werror`): rewrite the call instead.
- **clang-format 20.1.8** on every file you touch (the repository's `.clang-format`; CI checks it):
  `pip install clang-format==20.1.8`, then `clang-format -i <files>`. Or let it be done at
  every commit: `pip install pre-commit`, then `pre-commit install` once (`.pre-commit-config.yaml`).
  When the check fails, the run keeps a ready patch, the artifact `clang-format-patch`:
  `git apply clang-format.patch`.
- **Tests first** where you can: a fix comes with a test that fails without it
  ([`docs/en/10-testing.md`](docs/en/10-testing.md)).
- No machine-specific paths in tracked files. `python scripts/check_repository.py` must pass.
- Style and naming: [`docs/en/11-coding-standards.md`](docs/en/11-coding-standards.md).

## Pull requests

- **One change per pull request**, small enough to read. Several fixes are several pull
  requests; it lets each be taken or left on its own.
- Based on the current `main`. If `main` moves on and your branch conflicts, rebase it.
- Commits follow [Conventional Commits](https://www.conventionalcommits.org/)
  (`fix(data): ...`, `feat(app): ...`) and say what the change is.
- Say what you checked and on which system, and what you could not check.
- CI builds and tests on Windows and Linux (macOS when the maintainer runs it by hand, and
  before every release); a first-time contributor's run starts once
  the maintainer approves it. Only green pull requests are merged, always by "Rebase and
  merge", so that `main` stays one straight line.

## Use of AI

AI tools are welcome; this project is written with one (see the README). The author of a pull
request answers for it all the same: read what the tool wrote, test it, and make sure it keeps
the rules above, the first three above all.

## License

By contributing you agree that your work is licensed under
[GPL-3.0-or-later](LICENSE), as the rest of mm6r.
