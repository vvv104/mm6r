#!/usr/bin/env python3
"""Checks a package for players before it is given out (docs/en/release.md).

Fails when a file in the zip
  * is original game data: known extension, or LOD / Smacker signature;
  * is a program's debug symbols (.pdb), which are kept apart from players;
  * holds a path of a developer's home directory (the build machine's own
    are GitHub's runners, whose user is "runneradmin" or "runner").

Usage: python scripts/check_package.py <package.zip>
"""

from __future__ import annotations

import sys
import zipfile
from pathlib import PurePosixPath

from check_repository import FORBIDDEN_EXTENSIONS, FORBIDDEN_SIGNATURES, MACHINE_PATH

RUNNER_USERS = {b"runneradmin", b"runner"}


def check_entry(name: str, data: bytes) -> list[str]:
    problems: list[str] = []
    if PurePosixPath(name).suffix.lower() in FORBIDDEN_EXTENSIONS:
        problems.append(f"{name}: original game file extension")
    if PurePosixPath(name).suffix.lower() == ".pdb":
        problems.append(f"{name}: debug symbols, not for players")
    for signature, kind in FORBIDDEN_SIGNATURES.items():
        if data.startswith(signature):
            problems.append(f"{name}: {kind} signature")
    for match in MACHINE_PATH.finditer(data):
        user = match.group().replace(b"\\", b"/").rstrip(b"/").rsplit(b"/", 1)[-1].lower()
        if user not in RUNNER_USERS:
            problems.append(f"{name}: a home directory's path at {match.start()}")
    return problems


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    problems: list[str] = []
    with zipfile.ZipFile(sys.argv[1]) as package:
        for name in package.namelist():
            problems += check_entry(name, package.read(name))
    for problem in problems:
        print(problem)
    print(f"{sys.argv[1]}: {'problems found' if problems else 'clean'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
