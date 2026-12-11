#!/bin/sh
# Test 125: Ghost spawn energy clamped to g_ghost_energy_max
# CVars: ghost 1, loadout 2 (Spectre, start 90), g_ghost_energy_max 50, autostart, failrun
# Erwünschte Marker: kit ENERGY=50 (loadout 2), ENERGY=50 (loadout 2)
# Anti-Patterns: keine Fatal-Warnung
#
# Spectre normally spawns with 90 energy; with a server max of 50 the spawn
# energy (announce + actual) must clamp to 50 instead of exceeding the max.
exec tests/helpers/autostart_test.sh \
    --autostart \
    --startwave 1 \
    --timeout 60 \
    --extra-args "+set g_neonwave_ghost 1 +set g_ghost_loadout 2 +set g_ghost_energy_max 50 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1" \
    --expected 'Ghost: kit ENERGY=50 (loadout 2)' \
    --expected 'Ghost: .* ENERGY=50 (loadout 2)' \
    "$@"
