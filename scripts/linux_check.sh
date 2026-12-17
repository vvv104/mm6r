#!/usr/bin/env bash
# The Linux Clang job of CI (.github/workflows/ci.yml) run on this machine,
# under WSL or on Linux, so that what only Linux's standard library finds
# costs no GitHub minutes; with --tidy, also clang-tidy, which CI does not
# run: by hand before a pull request is merged (docs/en/10-testing.md).
#
#   scripts/linux_check.sh [--tidy | --tidy-all] [--setup]
#
# The working tree (tracked files and new ones not ignored, changes not yet
# committed too) is copied into $MM6R_LINUX_CHECK_DIR (default
# ~/mm6r-linux-check) and built there with clang, ccache and the release
# profile; then the tests and clang-format; with --tidy clang-tidy on the
# .cpp files changed since origin/main, with --tidy-all on all of them,
# in parallel. --setup installs the tools first
# (apt: clang, ccache, rsync; a virtual environment with Conan, CMake,
# Ninja, clang-tidy and clang-format of CI's versions).
set -euo pipefail

source_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# The tree is often on a Windows drive, owned by another user to Linux.
src_git() { git -c safe.directory="$source_dir" -C "$source_dir" "$@"; }
work="${MM6R_LINUX_CHECK_DIR:-$HOME/mm6r-linux-check}"
venv="${MM6R_LINUX_CHECK_VENV:-$HOME/.mm6r-linux-check-venv}"
tidy=none
setup=false
for arg in "$@"; do
    case "$arg" in
    --tidy) tidy=changed ;;
    --tidy-all) tidy=all ;;
    --setup) setup=true ;;
    *)
        echo "unknown option: $arg" >&2
        exit 2
        ;;
    esac
done

if $setup; then
    sudo apt-get update -q
    sudo apt-get install -y -q clang ccache rsync python3-venv pkg-config
    python3 -m venv "$venv"
    "$venv/bin/pip" install -q --upgrade pip
    "$venv/bin/pip" install -q conan ninja cmake "clang-tidy~=20.1" clang-format==20.1.8
fi
# shellcheck disable=SC1091
source "$venv/bin/activate"
export CC=clang CXX=clang++
export CMAKE_C_COMPILER_LAUNCHER=ccache CMAKE_CXX_COMPILER_LAUNCHER=ccache

echo "== copying the working tree to $work"
mkdir -p "$work"
(cd "$source_dir" && src_git ls-files -z --cached --others --exclude-standard) |
    rsync -a --from0 --files-from=- --checksum "$source_dir/" "$work/"
# Files gone from the tree go from the copy too (the build stays).
(cd "$source_dir" && src_git ls-files --cached --others --exclude-standard) | sort >"$work/.tracked"
(cd "$work" && find . -path ./build -prune -o -path ./.git -prune -o -type f -print | sed 's#^\./##' |
    grep -v '^\.tracked$' | sort | comm -13 .tracked - | xargs -r rm -f)

cd "$work"
if [ ! -f build/ci/conan_toolchain.cmake ] || [ conanfile.py -nt build/ci/conan_toolchain.cmake ]; then
    echo "== dependencies"
    conan profile detect --force >/dev/null
    conan install . -pr:a conan/profiles/release --output-folder=build/ci --build=missing \
        -c tools.system.package_manager:mode=install -c tools.system.package_manager:sudo=True
fi
echo "== configure, build, test"
cmake --preset ci >/dev/null
cmake --build --preset ci
ctest --preset ci

echo "== clang-format"
src_git ls-files '*.h' '*.cpp' | xargs clang-format --dry-run --Werror

if [ "$tidy" != none ]; then
    echo "== clang-tidy"
    if [ "$tidy" = all ]; then
        files=$(src_git ls-files 'src/*.cpp' 'apps/*.cpp' 'tools/*.cpp')
    else
        files=$( (src_git diff --name-only origin/main -- 'src/*.cpp' 'apps/*.cpp' 'tools/*.cpp'
            src_git ls-files --others --exclude-standard 'src/*.cpp' 'apps/*.cpp' 'tools/*.cpp') |
            sort -u | while read -r f; do [ -f "$f" ] && echo "$f"; done)
    fi
    # Only those built here: the Total Commander plugin is Windows' alone.
    files=$(echo "$files" | while read -r f; do
        [ -n "$f" ] && grep -qF "/$f\"" build/ci/compile_commands.json && echo "$f"
    done || true)
    if [ -n "$files" ]; then
        echo "$files" | xargs -P "$(nproc)" -n 4 clang-tidy -p build/ci --quiet
    fi
fi
echo "== all passed"
