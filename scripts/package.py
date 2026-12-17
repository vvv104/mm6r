#!/usr/bin/env python3
"""Packs the release build into a zip for players (docs/en/release.md).

The zip is unpacked into the original game's folder (ADR-0017):

  mm6r.exe               the program, beside the game's MM6.exe
  msvcp140*.dll, ...     the MSVC runtime the program needs (app-local)
  mm6r/rules, ui, lang   mm6r's own files
  mm6r-readme.txt        packaging/mm6r-readme.txt

Nothing of the original goes in: mm6r makes its images from the player's
game on the first start (mm6r/mm6r-ui).

Usage: python scripts/package.py [--build build/release] [--out dist]
The MSVC runtime is found by vswhere, or in VCToolsRedistDir when set.
"""

from __future__ import annotations

import argparse
import datetime
import os
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OWN_FOLDERS = ("rules", "ui", "lang")
RUNTIME = ("msvcp140.dll", "msvcp140_2.dll", "vcruntime140.dll", "vcruntime140_1.dll")


def runtime_folder() -> Path:
    """The x64 MSVC CRT folder of the newest Visual Studio."""
    roots: list[Path] = []
    if os.environ.get("VCToolsRedistDir"):
        roots.append(Path(os.environ["VCToolsRedistDir"]))
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)"))
    vswhere = vswhere / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if vswhere.is_file():
        found = subprocess.run(
            [str(vswhere), "-latest", "-products", "*", "-property", "installationPath"],
            check=True, capture_output=True, text=True,
        ).stdout.strip()
        if found:
            roots.extend(sorted((Path(found) / "VC" / "Redist" / "MSVC").glob("*"), reverse=True))
    for root in roots:
        for crt in sorted(root.glob("x64/Microsoft.VC*.CRT"), reverse=True):
            if all((crt / name).is_file() for name in RUNTIME):
                return crt
    raise SystemExit("the MSVC runtime (VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT) is not found")


def version() -> str:
    """The date and the commit: mm6r-2026-12-17-a9fe489."""
    commit = subprocess.run(
        ["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, check=True, capture_output=True, text=True
    ).stdout.strip()
    dirty = subprocess.run(["git", "status", "--porcelain"], cwd=ROOT, check=True, capture_output=True,
                           text=True).stdout.strip()
    return f"{datetime.date.today().isoformat()}-{commit}{'-dirty' if dirty else ''}"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build", type=Path, default=ROOT / "build" / "release")
    parser.add_argument("--out", type=Path, default=ROOT / "dist")
    args = parser.parse_args()

    exe = args.build / "apps" / "mm6r" / "mm6r.exe"
    if not exe.is_file():
        raise SystemExit(f"{exe}: not built (cmake --build --preset release)")
    crt = runtime_folder()
    args.out.mkdir(parents=True, exist_ok=True)
    target = args.out / f"mm6r-{version()}.zip"

    with zipfile.ZipFile(target, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        archive.write(exe, "mm6r.exe")
        for name in RUNTIME:
            archive.write(crt / name, name)
        for folder in OWN_FOLDERS:
            for file in sorted((ROOT / folder).rglob("*")):
                if file.is_file():
                    archive.write(file, f"mm6r/{file.relative_to(ROOT).as_posix()}")
        archive.write(ROOT / "packaging" / "mm6r-readme.txt", "mm6r-readme.txt")
    print(target)
    return 0


if __name__ == "__main__":
    sys.exit(main())
