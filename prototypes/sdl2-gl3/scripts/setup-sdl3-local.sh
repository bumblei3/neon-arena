#!/usr/bin/env bash
# Build SDL3 + SDL3_mixer from source into a durable per-user prefix for
# local prototype builds. Mirrors the "Build SDL3 + SDL3_mixer from source"
# step in .github/workflows/prototype-gl3.yml (same branches), so a local
# build links the same versions CI tests against.
#
# Why: Ubuntu ships no SDL3_mixer package (and on some releases no
# libsdl3-dev), and mixer release-3.2.x needs SDL >= 3.4.0. A prefix under
# /tmp disappears on reboot.
#
# Usage: scripts/setup-sdl3-local.sh [prefix]
#   default prefix: ~/.local/opt/neon-sdl3 (CMakeLists.txt and
#   tests/run_tests.sh pick it up automatically)
set -euo pipefail

PREFIX="${1:-$HOME/.local/opt/neon-sdl3}"
SRC="$(mktemp -d "${TMPDIR:-/tmp}/neon-sdl3-src.XXXXXX")"
trap 'rm -rf "$SRC"' EXIT
JOBS="$(nproc 2>/dev/null || echo 4)"

build() {  # name branch [extra cmake args...]
    local name="$1" branch="$2"; shift 2
    echo "==> $name ($branch) -> $PREFIX"
    git clone -q --depth 1 -b "$branch" "https://github.com/libsdl-org/$name" "$SRC/$name"
    cmake -S "$SRC/$name" -B "$SRC/$name/build" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" "$@" >/dev/null
    cmake --build "$SRC/$name/build" -j"$JOBS" >/dev/null
    cmake --install "$SRC/$name/build" >/dev/null
}

build SDL release-3.4.x -DSDL_TEST_LIBRARY=OFF
build SDL_mixer release-3.2.x -DCMAKE_PREFIX_PATH="$PREFIX"

echo
echo "SDL3 $(pkg-config --modversion --with-path="$PREFIX/lib/pkgconfig" sdl3 2>/dev/null || echo '?')," \
     "SDL3_mixer $(pkg-config --modversion --with-path="$PREFIX/lib/pkgconfig" sdl3-mixer 2>/dev/null || echo '?')" \
     "installed in $PREFIX"
echo "Reconfigure: cmake -S . -B build -U 'SDL3*' -DCMAKE_PREFIX_PATH=$PREFIX"
