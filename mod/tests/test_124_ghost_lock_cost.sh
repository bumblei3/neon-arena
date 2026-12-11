#!/bin/sh
# Test 124: Ghost lockdown cost (Infiltrator baseline)
# CVars: ghost 1, loadout 0, g_ghost_locktest 1, autostart, failrun
# Erwünschte Marker: ENERGY=80 (loadout 0), LOCK cost=50 cd=20000 (loadout 0)
# Anti-Patterns: keine Fatal-Warnung
#
# Baseline counterpart to test 123: non-Saboteur loadouts pay the full
# GH_LOCK_COST, and the miss-refund returns exactly that amount.
exec tests/helpers/autostart_test.sh \
    --autostart \
    --startwave 1 \
    --timeout 60 \
    --extra-args "+set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_ghost_locktest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1" \
    --expected 'Ghost: .* ENERGY=80 (loadout 0)' \
    --expected 'Ghost: LOCK cost=50 cd=20000 (loadout 0)' \
    "$@"
