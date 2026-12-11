#!/bin/bash
# Test runner for NeonArena SDL2-GL3 Prototype
set -e

cd "$(dirname "$0")"

# --- SDL3 / SDL3_mixer ------------------------------------------------
# CI builds both from source into a prefix and exports PKG_CONFIG_PATH
# (see .github/workflows/prototype-gl3.yml). Locally the same prefix can
# be pointed at with SDL3_PREFIX; if it is unset, the prefix from
# scripts/setup-sdl3-local.sh (~/.local/opt/neon-sdl3) is used, then a
# legacy source build in /tmp/sdl3root/usr.
SDL_CFLAGS=""; SDL_LIBS=""; SDL_MIXER_LIBS=""
setup_sdl() {
    local prefix="${SDL3_PREFIX:-}"
    if [ -z "$prefix" ] && [ -f "$HOME/.local/opt/neon-sdl3/lib/pkgconfig/sdl3-mixer.pc" ]; then
        prefix="$HOME/.local/opt/neon-sdl3"
    elif [ -z "$prefix" ] && [ -f /tmp/sdl3root/usr/lib/pkgconfig/sdl3-mixer.pc ]; then
        prefix=/tmp/sdl3root/usr
    fi
    local libdirs=""
    if [ -n "$prefix" ]; then
        export PKG_CONFIG_PATH="$prefix/lib/pkgconfig:$prefix/lib/x86_64-linux-gnu/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
        # Prebuilt/SDK-Prefix-Bibliotheken stehen nicht im ld.so-Pfad: ohne
        # LD_LIBRARY_PATH scheitern die ausgefuehrten Binaries mit
        # "error while loading shared libraries".
        export LD_LIBRARY_PATH="$prefix/lib/x86_64-linux-gnu:$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
        # Mixer lives in lib/, SDL3 in lib/<triplet>/ on this layout.
        for d in "$prefix/lib/x86_64-linux-gnu" "$prefix/lib"; do
            [ -d "$d" ] && libdirs="-L$d $libdirs"
        done
    fi
    if pkg-config --exists sdl3 sdl3-mixer 2>/dev/null; then
        SDL_CFLAGS=$(pkg-config --cflags sdl3 sdl3-mixer)
        SDL_LIBS="$libdirs$(pkg-config --libs sdl3 sdl3-mixer)"
        SDL_MIXER_LIBS="-lSDL3_mixer"
    elif pkg-config --exists sdl3 2>/dev/null; then
        # Mixer missing: everything that only needs SDL3 still runs.
        SDL_CFLAGS=$(pkg-config --cflags sdl3)
        SDL_LIBS="$libdirs$(pkg-config --libs sdl3)"
        echo "WARNING: sdl3-mixer nicht gefunden - Audio-Tests werden uebersprungen." >&2
    else
        echo "ERROR: SDL3 nicht gefunden (SDL3_PREFIX=/pfad/zu/prefix setzen)" >&2
        exit 1
    fi
}
setup_sdl

# Build-Artefakte immer aufraeumen, auch wenn das Skript abbricht.
TEST_BINS="test_wave_config test_modifier test_game test_game_state test_spatial_hash test_audio test_savegame test_music test_audio_polish test_integration test_overclock test_echo test_bot_ai test_ghost test_md3 test_world_bsp test_wave_editor test_map_validator test_replay_recorder test_balancing test_gamepad test_perf_profiler test_achievements test_unlocks test_playtest test_hud_space test_hit_direction test_death_cause test_tutorial test_map_items test_damage_boost test_movement test_map_arena test_map_nav test_map_movers test_wave_stats test_last_bots test_underwater test_user_paths"
cleanup() { rm -f $TEST_BINS; }
trap cleanup EXIT

echo "=== Building Tests ==="

# --- 1. Wave Config Tests (standalone, no game.h) ---
echo ""
echo "=== Building Wave Config Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -o test_wave_config test_wave_config.cpp -I../src

echo ""
echo "=== Running Wave Config Tests ==="
./test_wave_config

# --- 2. Modifier System Tests ---
echo ""
echo "=== Building Modifier Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_modifier test_modifier.cpp ../src/modifier.cpp

echo ""
echo "=== Running Modifier Tests ==="
./test_modifier

# --- 3. Unit Tests (mock-based) ---
echo ""
echo "=== Building Unit Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -o test_game test_game.cpp

echo ""
echo "=== Running Unit Tests ==="
./test_game

# --- HUD projection (header-only, no GL) ---
echo ""
echo "=== Building HUD Space Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_hud_space test_hud_space.cpp

echo ""
echo "=== Running HUD Space Tests ==="
./test_hud_space

# --- HUD hit-direction arcs (header-only) ---
echo ""
echo "=== Building Hit Direction Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_hit_direction test_hit_direction.cpp

echo ""
echo "=== Running Hit Direction Tests ==="
./test_hit_direction

# --- Game-over death cause (header-only) ---
echo ""
echo "=== Building Death Cause Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_death_cause test_death_cause.cpp

echo ""
echo "=== Running Death Cause Tests ==="
./test_death_cause

# --- Tutorial steps (header-only) ---
echo ""
echo "=== Building Tutorial Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_tutorial test_tutorial.cpp

echo ""
echo "=== Running Tutorial Tests ==="
./test_tutorial

# --- DMG BOOST scale (header-only) ---
echo ""
echo "=== Building Damage Boost Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_damage_boost test_damage_boost.cpp

echo ""
echo "=== Running Damage Boost Tests ==="
./test_damage_boost

# --- Map pickups (header-only) ---
echo ""
echo "=== Building Map Item Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_map_items test_map_items.cpp

echo ""
echo "=== Running Map Item Tests ==="
./test_map_items

# --- View-relative movement (header-only) ---
echo ""
echo "=== Building Movement Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_movement test_movement.cpp

echo ""
echo "=== Running Movement Tests ==="
./test_movement

# --- 3. Game State Feature Tests (splitter, HUD) ---
echo ""
echo "=== Building Game State Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -o test_game_state test_game_state.cpp

echo ""
echo "=== Running Game State Tests ==="
./test_game_state

# --- 4. Spatial Hash Tests ---
echo ""
echo "=== Building Spatial Hash Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -o test_spatial_hash test_spatial_hash.cpp -I../src

echo ""
echo "=== Running Spatial Hash Tests ==="
./test_spatial_hash

# --- 5. Audio Manager Logic Tests (real AudioManager, pure math paths) ---
if [ -n "$SDL_MIXER_LIBS" ]; then
    echo ""
    echo "=== Building Audio Tests ==="
    g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_audio test_audio.cpp ../src/audio_manager.cpp $SDL_LIBS $SDL_MIXER_LIBS

    echo ""
    echo "=== Running Audio Tests ==="
    ./test_audio

    # --- 7. Music Generator Tests ---
    echo ""
    echo "=== Building Music Tests ==="
    g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_music test_music.cpp ../src/music_generator.cpp ../src/audio_polish.cpp ../src/audio_manager.cpp $SDL_LIBS $SDL_MIXER_LIBS

    echo ""
    echo "=== Running Music Tests ==="
    ./test_music

    # --- 7b. Audio Polish Tests ---
    echo ""
    echo "=== Building Audio Polish Tests ==="
    g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_audio_polish test_audio_polish.cpp ../src/audio_polish.cpp ../src/audio_manager.cpp $SDL_LIBS $SDL_MIXER_LIBS

    echo ""
    echo "=== Running Audio Polish Tests ==="
    ./test_audio_polish
else
    echo ""
    echo "=== Skipping Audio Tests (sdl3-mixer nicht verfuegbar) ==="
fi

# --- 6. Savegame Tests ---
echo ""
echo "=== Building Savegame Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_savegame test_savegame.cpp ../src/savegame.cpp ../src/achievements.cpp ../src/overclock.cpp ../src/cover.cpp $SDL_LIBS

echo ""
echo "=== Running Savegame Tests ==="
./test_savegame

# --- 7. Integration Tests (Module-Level) ---
echo ""
echo "=== Building Integration Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -o test_integration test_integration.cpp

echo ""
echo "=== Running Integration Tests ==="
./test_integration

# --- 8. Particle ECS Tests ---
echo ""
echo "=== Building Particle ECS Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_particle_ecs test_particle_ecs.cpp ../src/particle_ecs.cpp

echo ""
echo "=== Running Particle ECS Tests ==="
./test_particle_ecs

# --- 9. Overclock Upgrade Tests ---
echo ""
echo "=== Building Overclock Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -o test_overclock test_overclock.cpp

echo ""
echo "=== Running Overclock Tests ==="
./test_overclock

# --- 10. Echo System Tests ---
echo ""
echo "=== Building Echo Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_echo test_echo.cpp ../src/echo.cpp

echo ""
echo "=== Running Echo Tests ==="
./test_echo

# --- 11. Bot AI Tests ---
echo ""
echo "=== Building Bot AI Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_bot_ai test_bot_ai.cpp ../src/bot_ai.cpp

echo ""
echo "=== Running Bot AI Tests ==="
./test_bot_ai

# --- Ghost rules ---
echo ""
echo "=== Building Ghost Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_ghost test_ghost.cpp

echo ""
echo "=== Running Ghost Tests ==="
./test_ghost

# --- MD3 model parser (synthetic fixture, no GL context needed) ---
echo ""
echo "=== Building MD3 Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $SDL_CFLAGS -o test_md3 test_md3.cpp ../src/md3.cpp $SDL_LIBS -lGLEW -lGL -lz

echo ""
echo "=== Running MD3 Tests ==="
./test_md3

# --- World BSP parser/collision (synthetic fixture, no GL needed) ---
echo ""
echo "=== Building World BSP Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $SDL_CFLAGS -o test_world_bsp test_world_bsp.cpp ../src/world_bsp.cpp $SDL_LIBS -lGLEW -lGL -lz

echo ""
echo "=== Running World BSP Tests ==="
./test_world_bsp

# --- Map arena (BSP collision/movement/spawns, synthetic map, no GL) ---
echo ""
echo "=== Building Map Arena Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $SDL_CFLAGS -o test_map_arena test_map_arena.cpp ../src/map_arena.cpp ../src/map_movers.cpp ../src/md3.cpp ../src/map_nav.cpp ../src/world_bsp.cpp $SDL_LIBS -lGLEW -lGL -lz

echo ""
echo "=== Running Map Arena Tests ==="
./test_map_arena

# --- Map nav (walk graph, A*, partial paths; synthetic map, no GL) ---
echo ""
echo "=== Building Map Nav Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $SDL_CFLAGS -o test_map_nav test_map_nav.cpp ../src/map_arena.cpp ../src/map_movers.cpp ../src/md3.cpp ../src/map_nav.cpp ../src/world_bsp.cpp $SDL_LIBS -lGLEW -lGL -lz

echo ""
echo "=== Running Map Nav Tests ==="
./test_map_nav

# --- Map movers (doors, lifts, buttons, triggers; synthetic map, no GL) ---
echo ""
echo "=== Building Map Mover Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $SDL_CFLAGS -o test_map_movers test_map_movers.cpp ../src/map_arena.cpp ../src/map_movers.cpp ../src/md3.cpp ../src/map_nav.cpp ../src/world_bsp.cpp $SDL_LIBS -lGLEW -lGL -lz

echo ""
echo "=== Running Map Mover Tests ==="
./test_map_movers

# --- Wave stats (per-wave playtest log; pure, no SDL) ---
echo ""
echo "=== Building Wave Stats Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_wave_stats test_wave_stats.cpp ../src/wave_stats.cpp

echo ""
echo "=== Running Wave Stats Tests ==="
./test_wave_stats

# --- Last bots of a wave (HUD arrows, hunt; pure, no SDL) ---
echo ""
echo "=== Building Last Bots Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_last_bots test_last_bots.cpp

echo ""
echo "=== Running Last Bots Tests ==="
./test_last_bots

# --- Under water (air, drowning, splash moments; pure, no SDL) ---
echo ""
echo "=== Building Underwater Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_underwater test_underwater.cpp

echo ""
echo "=== Running Underwater Tests ==="
./test_underwater

# --- User paths (options/savegame location; SDL pref path) ---
echo ""
echo "=== Building User Paths Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_user_paths test_user_paths.cpp $SDL_LIBS

echo ""
echo "=== Running User Paths Tests ==="
./test_user_paths env
./test_user_paths pref

# --- 12. Wave Editor Tests ---
echo ""
echo "=== Building Wave Editor Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_wave_editor test_wave_editor.cpp ../src/wave_editor.cpp

echo ""
echo "=== Running Wave Editor Tests ==="
./test_wave_editor

# --- 13. Map Validator Tests ---
echo ""
echo "=== Building Map Validator Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_map_validator test_map_validator.cpp ../src/map_validator.cpp

echo ""
echo "=== Running Map Validator Tests ==="
./test_map_validator

# --- 14. Replay Recorder Tests ---
echo ""
echo "=== Building Replay Recorder Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_replay_recorder test_replay_recorder.cpp ../src/replay_recorder.cpp

# --- Balancing Tests ---
echo ""
echo "=== Building Balancing Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_balancing test_balancing.cpp ../src/balancing.cpp

# --- Gamepad Input Tests ---
echo ""
echo "=== Building Gamepad Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $SDL_CFLAGS -o test_gamepad test_gamepad.cpp ../src/gamepad.cpp $SDL_LIBS

# --- Playtest Simulation Tests ---
echo ""
echo "=== Building Playtest Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_playtest test_playtest.cpp ../src/playtest.cpp ../src/balancing.cpp

echo ""
echo "=== Running Gamepad Tests ==="
./test_gamepad

echo ""
echo "=== Running Balancing Tests ==="
./test_balancing

echo ""
echo "=== Running Playtest Tests ==="
./test_playtest

echo ""
echo "=== Running Replay Recorder Tests ==="
./test_replay_recorder

# --- 15. Perf Profiler Tests ---
echo ""
echo "=== Building Perf Profiler Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_perf_profiler test_perf_profiler.cpp ../src/perf_profiler.cpp

echo ""
echo "=== Running Perf Profiler Tests ==="
./test_perf_profiler

# --- 16. Achievement System Tests ---
echo ""
echo "=== Building Achievement Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_achievements test_achievements.cpp ../src/achievements.cpp

echo ""
echo "=== Running Achievement Tests ==="
./test_achievements

echo ""
echo "=== Building Unlocks Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_unlocks test_unlocks.cpp ../src/achievements.cpp
echo "=== Running Unlocks Tests ==="
./test_unlocks

# --- Cleanup + Summary (EXIT-Trap laeuft auch bei Fehlern) ---
cleanup
echo ""
echo "=== ALL TESTS PASSED ==="
