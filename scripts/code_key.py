#!/usr/bin/env python3
"""Prints a key of the code of a commit: the hash of its files but those CI
does not build for (docs/** and *.md at the top, the paths-ignore of
.github/workflows/ci.yml).

CI keeps the Windows program of a full run under this key, and the release
of a tag packs the program kept for its key, built and tested on every
platform by a run that passed (docs/en/release.md): a commit that changed
only the documents, the changelog among them, has the key of the code
under it.

Usage: python scripts/code_key.py [commit]   (HEAD by default)
"""

from __future__ import annotations

import hashlib
import subprocess
import sys


def ignored(path: str) -> bool:
    """A path CI is not run for."""
    return path.startswith("docs/") or ("/" not in path and path.endswith(".md"))


def main() -> int:
    commit = sys.argv[1] if len(sys.argv) > 1 else "HEAD"
    listing = subprocess.run(
        ["git", "ls-tree", "-r", "--full-tree", "-z", commit], check=True, capture_output=True
    ).stdout
    digest = hashlib.sha256()
    for entry in listing.split(b"\0"):
        if not entry:
            continue
        meta, path = entry.split(b"\t", 1)
        if not ignored(path.decode("utf-8")):
            digest.update(meta + b"\t" + path + b"\0")
    # As bytes: on Windows a text stream ends the line with \r\n, and the \r
    # would go into the artifact's name in a shell's $(...).
    sys.stdout.buffer.write(digest.hexdigest()[:20].encode() + b"\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
