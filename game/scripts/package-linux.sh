#!/bin/bash
# Build the game out-of-source and pack a runnable Linux tarball.
# Output: game/dist/neonarena-<version>-linux-x86_64.tar.gz
set -euo pipefail

SRC_DIR="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$SRC_DIR/VERSION")"
BUILD_DIR="${BUILD_DIR:-$SRC_DIR/build-release}"
DIST_DIR="$SRC_DIR/dist"
PKG="neonarena-${VERSION}-linux-x86_64"

echo "Packaging NeonArena v${VERSION} (out-of-source build in ${BUILD_DIR})"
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
cp "$SRC_DIR/../LICENSE" "${DIST_DIR}/${PKG}/LICENSE"
mkdir -p "${DIST_DIR}/${PKG}/assets/fonts"
cp "$SRC_DIR/assets/fonts/menu_atlas.png" "${DIST_DIR}/${PKG}/assets/fonts/"

# Bundle SDL3 / SDL3_mixer: few distros ship them, and the binary's runpath
# points at the build machine's prefix. run.sh puts lib/ on the loader path.
mkdir -p "${DIST_DIR}/${PKG}/lib"
SDL_LIBS=$(ldd "$BUILD_DIR/neon-arena" | awk '/libSDL3/ && $3 ~ /^\// {print $3}')
[ -n "$SDL_LIBS" ] || { echo "no SDL3 libraries found via ldd"; exit 1; }
for lib in $SDL_LIBS; do cp -L "$lib" "${DIST_DIR}/${PKG}/lib/"; done
cat > "${DIST_DIR}/${PKG}/run.sh" <<'RUN'
#!/bin/sh
# Start NeonArena with the bundled SDL3 libraries.
cd "$(dirname "$0")" && LD_LIBRARY_PATH="$PWD/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" exec ./neon-arena "$@"
RUN
chmod +x "${DIST_DIR}/${PKG}/run.sh"

TARBALL="${DIST_DIR}/${PKG}.tar.gz"
tar -czf "$TARBALL" -C "$DIST_DIR" "$PKG"
echo "Wrote ${TARBALL}"
sha256sum "$TARBALL"
