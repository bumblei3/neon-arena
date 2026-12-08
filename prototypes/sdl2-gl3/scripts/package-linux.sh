#!/bin/bash
# Build the prototype out-of-source and pack a runnable Linux tarball.
# Output: prototypes/sdl2-gl3/dist/neonarena-prototype-<version>-linux-x86_64.tar.gz
set -euo pipefail

SRC_DIR="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$SRC_DIR/VERSION")"
BUILD_DIR="${BUILD_DIR:-$SRC_DIR/build-release}"
DIST_DIR="$SRC_DIR/dist"
PKG="neonarena-prototype-${VERSION}-linux-x86_64"

echo "Packaging NeonArena prototype v${VERSION} (out-of-source build in ${BUILD_DIR})"
CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Release)
if [ -n "${NEON_VCPKG_ROOT:-}" ]; then
  CMAKE_ARGS+=(-DCMAKE_TOOLCHAIN_FILE="$NEON_VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
               -DVCPKG_MANIFEST_DIR="$SRC_DIR"
               -DVCPKG_INSTALLED_DIR="$SRC_DIR/build/vcpkg_installed")
fi
cmake -S "$SRC_DIR" -B "$BUILD_DIR" "${CMAKE_ARGS[@]}"
cmake --build "$BUILD_DIR" -j"$(nproc)"

# Smoke gate: the headless balance sim must run before we ship the binary.
"$BUILD_DIR/neon-arena" --playtest 5 > /dev/null

rm -rf "${DIST_DIR:?}/${PKG}"
mkdir -p "${DIST_DIR}/${PKG}"
cp "$BUILD_DIR/neon-arena" "${DIST_DIR}/${PKG}/neon-arena"
cp "$SRC_DIR/README-quickstart.md" "${DIST_DIR}/${PKG}/README.md"
cp "$SRC_DIR/VERSION" "${DIST_DIR}/${PKG}/VERSION"
mkdir -p "${DIST_DIR}/${PKG}/assets/fonts"
cp "$SRC_DIR/assets/fonts/menu_atlas.png" "${DIST_DIR}/${PKG}/assets/fonts/"

TARBALL="${DIST_DIR}/${PKG}.tar.gz"
tar -czf "$TARBALL" -C "$DIST_DIR" "$PKG"
echo "Wrote ${TARBALL}"
sha256sum "$TARBALL"
