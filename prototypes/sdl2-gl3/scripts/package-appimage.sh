#!/bin/bash
# Build a Linux AppImage for the prototype with linuxdeploy (+ SDL plugin).
# Downloads the linuxdeploy tools once into ~/.cache/neon-linuxdeploy.
# Output: prototypes/sdl2-gl3/dist/NeonArena_Prototype-<version>-x86_64.AppImage
set -euo pipefail

SRC_DIR="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$SRC_DIR/VERSION")"
BUILD_DIR="${BUILD_DIR:-$SRC_DIR/build-release}"
DIST_DIR="$SRC_DIR/dist"
APPDIR="$DIST_DIR/appdir"
TOOLS_DIR="${LINUXDEPLOY_CACHE:-$HOME/.cache/neon-linuxdeploy}"

echo "Building NeonArena prototype v${VERSION} (AppImage)"
CMAKE_ARGS=(-DCMAKE_BUILD_TYPE=Release)
if [ -n "${NEON_VCPKG_ROOT:-}" ]; then
  CMAKE_ARGS+=(-DCMAKE_TOOLCHAIN_FILE="$NEON_VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
               -DVCPKG_MANIFEST_DIR="$SRC_DIR"
               -DVCPKG_INSTALLED_DIR="$SRC_DIR/build/vcpkg_installed")
fi
cmake -S "$SRC_DIR" -B "$BUILD_DIR" "${CMAKE_ARGS[@]}" > /dev/null
cmake --build "$BUILD_DIR" -j"$(nproc)" > /dev/null
"$BUILD_DIR/neon-arena" --playtest 5 > /dev/null || { echo "playtest smoke failed"; exit 1; }

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" \
         "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
cp "$BUILD_DIR/neon-arena" "$APPDIR/usr/bin/neon-arena"
cp "$SRC_DIR/neon-arena-prototype.desktop" "$APPDIR/usr/share/applications/"
cp "$SRC_DIR/assets/neon-arena-prototype.png" "$APPDIR/usr/share/icons/hicolor/256x256/apps/"
mkdir -p "$APPDIR/usr/share/neon-arena-prototype/fonts"
cp "$SRC_DIR/assets/fonts/menu_atlas.png" "$APPDIR/usr/share/neon-arena-prototype/fonts/"
mkdir -p "$APPDIR/usr/share/doc/neon-arena-prototype"
cp "$SRC_DIR/README-quickstart.md" "$APPDIR/usr/share/doc/neon-arena-prototype/README.md"

mkdir -p "$TOOLS_DIR"
LD="$TOOLS_DIR/linuxdeploy-x86_64.AppImage"
if [ ! -x "$LD" ]; then
  echo "Downloading linuxdeploy..."
  curl -fL -o "$LD" "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
  chmod +x "$LD"
fi
# NOTE: no --plugin sdl (that repo/release is gone); core linuxdeploy
# bundles SDL2/GLEW/zlib via ldd, verified working.

mkdir -p "$DIST_DIR"
(
  cd "$DIST_DIR"
  APPIMAGE_EXTRACT_AND_RUN=1 "$LD" --appdir "$APPDIR" \
    -e "$APPDIR/usr/bin/neon-arena" \
    --output appimage
)
ls -lh "$DIST_DIR"/*.AppImage
