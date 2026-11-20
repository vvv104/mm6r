#!/usr/bin/env python3
"""Repository hygiene checks run by CI and before commits.

Fails when a tracked file
  * is original game data: known extension, or LOD / Smacker signature;
  * contains a machine-specific path (a user home directory).

Usage: python scripts/check_repository.py [repository root]
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

FORBIDDEN_EXTENSIONS = {
    ".lod", ".snd", ".vid", ".smk", ".mm6", ".odm", ".ddm", ".blv", ".dlv",
    ".evt", ".str", ".bin", ".cue", ".mdf", ".mds", ".iso",
}

# Signatures at the start of a file.
FORBIDDEN_SIGNATURES = {
    b"LOD\x00": "LOD archive",
    b"SMK2": "Smacker video",
    b"SMK4": "Smacker video",
}

# A user home directory followed by a real name; documentation examples
# written as "C:\Users\..." or "/home/..." are allowed.
MACHINE_PATH = re.compile(
    rb"(?i)(?:[a-z]:[\\/]+users[\\/]+|/home/|/Users/)(?!\.\.\.)[a-z0-9_-]+"
)


def tracked_files(root: Path) -> list[Path]:
    output = subprocess.run(
        ["git", "ls-files", "-z"], cwd=root, check=True, capture_output=True
    ).stdout
    return [root / name for name in output.decode("utf-8").split("\0") if name]


def check_file(path: Path, root: Path) -> list[str]:
    relative = path.relative_to(root).as_posix()
    problems: list[str] = []
    if path.suffix.lower() in FORBIDDEN_EXTENSIONS:
        problems.append(f"{relative}: original game file extension")
    try:
        data = path.read_bytes()
    except FileNotFoundError:
        return problems  # deleted in the working tree
    for signature, kind in FORBIDDEN_SIGNATURES.items():
        if data.startswith(signature):
            problems.append(f"{relative}: {kind} signature")
    for match in MACHINE_PATH.finditer(data):
        line = data.count(b"\n", 0, match.start()) + 1
        problems.append(f"{relative}:{line}: machine-specific path")
    return problems


def main() -> int:
    root = Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
    problems = [p for f in tracked_files(root) for p in check_file(f, root)]
    for problem in problems:
        print(problem, file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
