# NeonArena Prototype — Quickstart

SDL2 + OpenGL 3.3 first-person wave-survival sketch. This is a playable
lab prototype, not the OpenArena mod (the product lives in ../../README.md).

## Run

    ./neon-arena            # menu: Start Arena / Start Ghost
    ./neon-arena --ghost    # skip the menu, Ghost loadout

Needs: SDL2, GLEW, OpenGL 3.3 driver (Mesa is fine), PulseAudio for sound
(falls back silently without it).

## Controls

Arena:
- WASD move, mouse aim, LMB fire, 1/2/3 weapons (Railgun/Lightning/Plasma)
- SPACE next wave, ESC pause

Ghost (StarCraft-style kit):
- G Scanner, H EMP, N/I Tac Nuke, J Cloak, RMB ADS scope
- F9 record replay, F8 playback

Both:
- F1 performance overlay, F10 wave-editor inspector
- Options (sensitivity, bloom) persist in neon-prototype-options.cfg
  next to the binary. A waves.json next to the binary overrides wave
  composition (written by the neon-tools wave editor).

## Build from source

    mkdir -p build && cd build
    cmake .. -DCMAKE_BUILD_TYPE=Release
    make -j$(nproc)

Tests: `bash ../tests/run_tests.sh` from the build directory's parent
prototype folder. Headless balance sim: `./neon-arena --playtest 20`.

## Known limits

- Procedural square arena only — OpenArena maps are not playable yet
  (neon-bsp-info in ../tools can already inspect OA pk3/BSP files).
- Bots are primitive shapes, font is a 5x7 bitmap font.
