# NeonArena Prototype — Quickstart

SDL3 + OpenGL 4.3 first-person wave-survival sketch. This is a playable
lab prototype, not the OpenArena mod (the product lives in ../../README.md).

## Run

    ./neon-arena            # menu: Start Arena / Start Ghost
    ./neon-arena --ghost    # skip the menu, Ghost loadout
    ./neon-arena --arena-map oa_dm1          # waves on an OpenArena map
    ./neon-arena --arena-map oa_dm1 --ghost  # same with the Ghost loadout

`--arena-map` loads `maps/<name>.bsp` from the OpenArena pk3s
(`/usr/share/games/openarena/baseoa` or `NEON_OA_BASE`). Bots route
around walls and up stairs (walk graph built on load), through
teleporters and over jump pads. The map's health, armor, weapons and
quad are pickups (`--view-item N` / `--take-item N` put the camera at
item N for screenshots). Doors open when you (or a bot) come near,
lifts rise when you step on them, buttons open their doors when you
walk into them, and some doors and buttons open when shot; bots ride
lifts and walk through doors that open by themselves. Map mode has no
savegames yet.

The main menu's MAP entry picks the map without the command line
(flat arena or any OA map; N toggles the neon look). The choice is
saved as `arena_map`/`map_neon` in `neon-prototype-options.cfg`.
`--screenshot <file.png> [--screenshot-frame N]` saves frame N and
quits; `NEON_NO_PVS=1` turns visibility culling off for comparisons.

## Visual check

    python3 tests/visual_check.py

Screenshots fixed scenes under Xvfb (menus, each weapon firing, Ghost,
looking down/up/right, oa_dm1 with and without the neon look), checks
that none is blank and that mouse pitch is not inverted, and writes
`build/visual-check/contact.png` to look over. Runs in CI too (artifact
neonarena-prototype-visual-check). Scene options, usable by hand:
`--arena` (Arena run on the flat arena, no menu), `--look <dx> <dy>`
(turn like a mouse motion, dy > 0 = down), `--weapon 1..3`, `--fire`.

## Playtest stats

Every wave appends one `WaveStats:` line to `neon-wave-stats.log` in
the data directory (see below): result (cleared/failed/quit/skipped), time,
kills, downs, damage taken, and per weapon the shots and hits in three
distance bands (near <= 15, mid <= 50, far) to the bot nearest the
crosshair. Summarize it and get an `--accuracy` value for the sim:

    python3 tools/wave_stats.py --loadout ghost


Needs: SDL3, SDL3_mixer, GLEW, OpenGL 4.3 driver (Mesa is fine),
PulseAudio for sound (falls back silently without it). For the tools
additionally zlib.

Prebuilt packages come from CI (Prototype SDL3-GL3 workflow):
Linux tarball and AppImage, a Windows artifact with neon-arena.exe,
the runtime DLLs and the tools (neon-tools, neon-bsp-info,
neon-bsp-view) beside them, and a Windows installer
(neonarena-prototype-<version>-windows-setup.exe, sources in
installer/).

## Controls

Arena:
- WASD move, mouse aim, LMB fire, 1/2/3 weapons (Railgun/Lightning/Plasma)
- SPACE jump, TAB next wave, ESC pause, F11 / Alt+Enter fullscreen

Ghost (StarCraft-style kit):
- G Scanner, H EMP, N/I Tac Nuke, J Cloak, RMB ADS scope
- F9 record replay, F8 playback

Both:
- F1 performance overlay, F10 wave-editor inspector
- Music adapts to the fight: layer intensity follows alive bots/boss,
  reverb widens in large arenas, boss waves play the BOSS scene
- Options, savegame, highscore, replay and the wave stats log live in
  the per-user data directory: `~/.local/share/neon-arena/` on Linux,
  `neon-arena` in `%APPDATA%` on Windows; `NEON_DATA_DIR` overrides it.
  Files from older versions in the working directory are copied there
  on first start (the old ones stay). A waves.json in the working
  directory overrides wave
  composition (written by the neon-tools wave editor).

## Build from source

Linux: distros ship no SDL3_mixer package (and some no libsdl3-dev), so
build both once into `~/.local/opt/neon-sdl3`, the same branches CI uses:

    scripts/setup-sdl3-local.sh

CMakeLists.txt, tools/CMakeLists.txt and tests/run_tests.sh pick that
prefix up automatically, and the binary finds the libraries via RPATH
(no LD_LIBRARY_PATH needed). Then:

    mkdir -p build && cd build
    cmake .. -DCMAKE_BUILD_TYPE=Release
    make -j$(nproc)

An existing build dir configured against another SDL3 needs its cached
paths dropped once: `cmake -S . -B build -U CMAKE_PREFIX_PATH -U 'SDL3*'`.

Runs natively on Wayland and on X11 (the startup log prints
`Video driver: wayland|x11`); `SDL_VIDEO_DRIVER=x11` is no longer needed.

Tools (neon-tools, neon-bsp-info, neon-bsp-view), from the
prototype folder:

    cmake -S tools -B build-tools
    cmake --build build-tools -j$(nproc)

Windows (MSVC, dependencies via the vcpkg manifest in this folder):

    cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
    cmake --build build-win --config Release
    build-win\Release\neon-arena.exe --playtest 20   # headless smoke test

Tests: `bash tests/run_tests.sh` from this prototype folder.
Headless balance sim: `./neon-arena --playtest 20` (Arena) or
`./neon-arena --playtest 20 --ghost` (Ghost sniper sim).
`--max-deaths N` runs until N deaths instead of the default 3, so
longer curves can be measured (`--playtest 50 --max-deaths 10`).
`--modifiers` additionally models the implemented wave modifiers
(SPEED_BOOST, SHIELD, REGENERATION, SPLITTER, FROST, FRENZY, VAMPIRE,
TIMELAPSE — including their fusions) — without it the sim is
optimistic from wave 12 onward. `--force-mod 0xNN` forces a modifier
mask for every wave instead of using the curve (0x01 SPEED_BOOST,
0x02 SHIELD, 0x04 REGENERATION, 0x08 SPLITTER, 0x10 FROST, 0x20 FRENZY,
0x40 VAMPIRE, 0x80 TIMELAPSE) — useful for isolated balance tests.
`--arena-map <name>` runs the sim on an OpenArena map (walls, sight
lines, bot paths; `--realistic` for the human-like aim and reaction
preset). A wave whose bots cannot reach the player in 120 s ends there
and counts as cleared; the report then shows how many waves timed out
and `Max Wave w/o Timeout`, the last wave before the first timeout,
which is the number to trust on that map. `NEON_SIM_DEBUG=1` prints
where the player and the bots left were at each timeout;
`NEON_SIM_SEED=n` runs another fixed seed (a single map run is chaotic:
compare sums over a few seeds).

## Known limits

- Procedural square arena only — OpenArena maps are not playable in the
  game yet. The tools can already inspect and walk them:
  neon-bsp-info reads OA pk3/BSP46 files, neon-bsp-view renders them
  (walk/fly, entity markers, animated movers, wave bots).
- In-game bots are primitive shapes (bsp-view uses real MD3 models).
  Menus use a baked Orbitron Bold atlas (assets/fonts/); HUD text
  uses a 5x7 bitmap font. Without the atlas next to the binary the
  menus fall back to the bitmap font.
