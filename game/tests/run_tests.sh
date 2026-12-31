#!/bin/bash
# Test runner for NeonArena (SDL3 game)

# Never on the speakers of whoever runs this.
export SDL_AUDIO_DRIVER=dummy
set -e

cd "$(dirname "$0")"

# --- SDL3 / SDL3_mixer ------------------------------------------------
# CI builds both from source into a prefix and exports PKG_CONFIG_PATH
# (see .github/workflows/game.yml). Locally the same prefix can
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

# --- Test table ---------------------------------------------------------
# One line per test, in run order: name | game sources | needs | run args
#   needs: sdl (SDL3), mixer (SDL3_mixer, skipped without it), gl (GLEW/GL/zlib)
# Each game source is compiled once (phase 1), every test binary is built
# in parallel (phase 2), then the tests run one after another (phase 3).
# TEST_JOBS overrides the parallelism (default: number of CPUs).
TESTS='
wave_config     |                                                        |           |
modifier        | gameplay/modifier                                      |           |
game            |                                                        |           |
hud_space       |                                                        |           |
glyph_text      |                                                        |           |
splash          |                                                        |           |
spawn_arc       |                                                        |           |
mod_drones      |                                                        |           |
rival           |                                                        |           |
hit_direction   |                                                        |           |
death_cause     |                                                        |           |
tutorial        |                                                        |           |
damage_boost    |                                                        |           |
map_items       |                                                        |           |
movement        |                                                        |           |
game_state      |                                                        |           |
spatial_hash    |                                                        |           |
audio           | audio/audio_manager audio/sfx_synth                                    | sdl mixer |
music           | audio/music_generator audio/audio_polish audio/audio_manager audio/sfx_synth | sdl mixer |
audio_polish    | audio/audio_polish audio/audio_manager audio/sfx_synth | sdl mixer |
savegame        | core/savegame gameplay/achievements gameplay/overclock world/cover gameplay/wave_editor gameplay/modifier | sdl |
integration     |                                                        |           |
particle_ecs    | render/particle_ecs                                    |           |
overclock       |                                                        |           |
echo            | gameplay/echo                                          |           |
bot_ai          | ai/bot_ai                                              |           |
ghost           |                                                        |           |
md3             | render/md3                                             | sdl gl    |
world_bsp       | world/world_bsp render/md3                             | sdl gl    |
map_arena       | world/map_arena world/map_movers render/md3 world/map_nav world/world_bsp | sdl gl |
map_nav         | world/map_arena world/map_movers render/md3 world/map_nav world/world_bsp | sdl gl |
map_movers      | world/map_arena world/map_movers render/md3 world/map_nav world/world_bsp | sdl gl |
wave_stats      | sim/wave_stats                                         |           |
last_bots       |                                                        |           |
special_tips    |                                                        |           |
steer_around    |                                                        |           |
underwater      |                                                        |           |
user_paths      |                                                        | sdl       | env;pref
wave_editor     | gameplay/wave_editor                                   |           |
gamepad         | input/gamepad                                          | sdl       |
pad_menu        |                                                        | sdl       |
hit_feel        |                                                        |           |
damage_numbers  |                                                        |           |
missions        |                                                        |           |
color_aid       |                                                        |           |
run_results     |                                                        |           |
balancing       | gameplay/balancing                                     |           |
playtest        | sim/playtest gameplay/balancing                        |           |
perf_profiler   | core/perf_profiler                                     |           |
frame_pacing    |                                                        |           |
sfx_synth       | audio/sfx_synth                                        |           |
difficulty      |                                                        |           |
juggernaut      |                                                        |           |
hive            |                                                        |           |
shop_rows       |                                                        |           |
weapon_spec     |                                                        |           |
masterpiece     |                                                        |           |
surge           |                                                        |           |
daily           |                                                        |           |
map_picks       |                                                        |           |
achievements    | gameplay/achievements                                  |           |
unlocks         | gameplay/achievements                                  |           |
'

JOBS="${TEST_JOBS:-$(nproc 2>/dev/null || echo 4)}"
CXX_BASE="g++ ${CXXFLAGS:-} -std=c++17 -O2 -I../src"
WORK="$(mktemp -d)"
TEST_BINS=""
cleanup() { rm -rf "$WORK"; [ -n "$TEST_BINS" ] && rm -f $TEST_BINS; true; }
trap cleanup EXIT

# Parse the table; tests that need the mixer are dropped without it.
NAMES=(); declare -A SRCS NEEDS ARGS
while IFS='|' read -r name srcs needs args; do
    name=$(echo $name); [ -z "$name" ] && continue
    needs=$(echo $needs)
    if [[ " $needs " == *" mixer "* ]] && [ -z "$SDL_MIXER_LIBS" ]; then
        echo "=== Skipping $name (sdl3-mixer nicht verfuegbar) ==="; continue
    fi
    NAMES+=("$name"); SRCS[$name]=$(echo $srcs); NEEDS[$name]=$needs; ARGS[$name]=$(echo $args)
    TEST_BINS="$TEST_BINS test_$name"
done <<< "$TESTS"

# Runs "label<TAB>command" lines with $JOBS in parallel; on a failure,
# prints that command's output and stops.
run_parallel() {
    local list="$1" failed=0
    printf '%s\n' "$list" | xargs -d '\n' -P "$JOBS" -I{} bash -c '
        label="${1%%	*}"; cmd="${1#*	}"
        if ! eval "$cmd" > "$2/$label.log" 2>&1; then touch "$2/$label.failed"; fi
    ' _ {} "$WORK"
    for f in "$WORK"/*.failed; do
        [ -e "$f" ] || continue
        failed=1; label=$(basename "$f" .failed)
        echo "=== BUILD FAILED: $label ===" >&2; cat "$WORK/$label.log" >&2
    done
    [ $failed = 0 ] || exit 1
}

echo "=== Building Tests ($JOBS parallel) ==="
# Phase 1: every game source once.
declare -A SEEN; OBJ_CMDS=""
for name in "${NAMES[@]}"; do
    for src in ${SRCS[$name]}; do
        [ -n "${SEEN[$src]:-}" ] && continue; SEEN[$src]=1
        obj="$WORK/${src//\//_}.o"
        OBJ_CMDS+="obj_${src//\//_}	$CXX_BASE $SDL_CFLAGS -c ../src/$src.cpp -o $obj"$'\n'
    done
done
[ -n "$OBJ_CMDS" ] && run_parallel "${OBJ_CMDS%$'\n'}"

# Phase 2: every test binary, linked against those objects.
BIN_CMDS=""
for name in "${NAMES[@]}"; do
    objs=""; for src in ${SRCS[$name]}; do objs+=" $WORK/${src//\//_}.o"; done
    libs=""; needs=" ${NEEDS[$name]} "
    [[ "$needs" == *" sdl "* ]] && libs+=" $SDL_LIBS"
    [[ "$needs" == *" mixer "* ]] && libs+=" $SDL_MIXER_LIBS"
    [[ "$needs" == *" gl "* ]] && libs+=" -lGLEW -lGL -lz"
    BIN_CMDS+="test_$name	$CXX_BASE $SDL_CFLAGS -o test_$name test_$name.cpp$objs$libs"$'\n'
done
run_parallel "${BIN_CMDS%$'\n'}"

# Phase 3: run them in table order.
for name in "${NAMES[@]}"; do
    echo ""
    echo "=== Running test_$name ==="
    if [ -n "${ARGS[$name]}" ]; then
        IFS=';' read -ra runs <<< "${ARGS[$name]}"
        for a in "${runs[@]}"; do ./test_$name $a; done
    else
        ./test_$name
    fi
done

echo ""
echo "=== ALL TESTS PASSED ==="
