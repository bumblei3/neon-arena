#!/bin/bash
# Test runner for NeonArena SDL2-GL3 Prototype
set -e

cd "$(dirname "$0")"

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

# --- 3. Game State Feature Tests (splitter, shake, HUD) ---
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
echo ""
echo "=== Building Audio Tests ==="
SDL_CFLAGS=$(pkg-config --cflags sdl3 sdl3-mixer)
SDL_LIBS=$(pkg-config --libs sdl3 sdl3-mixer)
g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_audio test_audio.cpp ../src/audio_manager.cpp $SDL_LIBS -lSDL3_mixer

echo ""
echo "=== Running Audio Tests ==="
./test_audio

# --- 6. Savegame Tests ---
echo ""
echo "=== Building Savegame Tests ==="
SDL_CFLAGS=$(pkg-config --cflags sdl3 sdl3-mixer)
SDL_LIBS=$(pkg-config --libs sdl3 sdl3-mixer)
g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_savegame test_savegame.cpp ../src/savegame.cpp ../src/achievements.cpp ../src/overclock.cpp ../src/cover.cpp $SDL_LIBS

echo ""
echo "=== Running Savegame Tests ==="
./test_savegame

# --- 7. Music Generator Tests ---
echo ""
echo "=== Building Music Tests ==="
SDL_CFLAGS=$(pkg-config --cflags sdl3 sdl3-mixer)
SDL_LIBS=$(pkg-config --libs sdl3 sdl3-mixer)
g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_music test_music.cpp ../src/music_generator.cpp ../src/audio_polish.cpp ../src/audio_manager.cpp $SDL_LIBS -lSDL3_mixer

echo ""
echo "=== Running Music Tests ==="
./test_music

# --- 7b. Audio Polish Tests ---
echo ""
echo "=== Building Audio Polish Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 $SDL_CFLAGS -I../src -o test_audio_polish test_audio_polish.cpp ../src/audio_polish.cpp ../src/audio_manager.cpp $SDL_LIBS -lSDL3_mixer

echo ""
echo "=== Running Audio Polish Tests ==="
./test_audio_polish

# --- Summary ---
echo ""
echo "=== ALL TESTS PASSED ==="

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
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $(pkg-config --cflags sdl3 sdl3-mixer) -o test_md3 test_md3.cpp ../src/md3.cpp $(pkg-config --libs sdl3 sdl3-mixer) -lGLEW -lGL -lz

echo ""
echo "=== Running MD3 Tests ==="
./test_md3

# --- World BSP parser/collision (synthetic fixture, no GL needed) ---
echo ""
echo "=== Building World BSP Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $(pkg-config --cflags sdl3 sdl3-mixer) -o test_world_bsp test_world_bsp.cpp ../src/world_bsp.cpp $(pkg-config --libs sdl3 sdl3-mixer) -lGLEW -lGL -lz

echo ""
echo "=== Running World BSP Tests ==="
./test_world_bsp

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

# --- Coop Tests ---
echo ""
echo "=== Building Coop Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src $(pkg-config --cflags sdl3 sdl3-mixer) -o test_coop test_coop.cpp ../src/coop.cpp $(pkg-config --libs sdl3 sdl3-mixer)

# --- Playtest Simulation Tests ---
echo ""
echo "=== Building Playtest Tests ==="
g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src -o test_playtest test_playtest.cpp ../src/playtest.cpp ../src/balancing.cpp

echo ""
echo "=== Running Coop Tests ==="
./test_coop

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

# Cleanup
rm -f test_wave_config test_modifier test_game test_game_state test_spatial_hash test_audio test_savegame test_music test_audio_polish test_integration test_overclock test_echo test_bot_ai test_ghost test_md3 test_world_bsp test_wave_editor test_map_validator test_replay_recorder test_balancing test_coop test_perf_profiler test_achievements test_playtest
