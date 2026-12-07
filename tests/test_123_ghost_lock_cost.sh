#!/bin/sh
# Test 123: Ghost lockdown cost (Saboteur discount)
# CVars: ghost 1, loadout 1, g_ghost_locktest 1, autostart, failrun
# Erwünschte Marker: ENERGY=70 (loadout 1), LOCK cost=35 cd=20000 (loadout 1)
# Anti-Patterns: keine Fatal-Warnung
#
# Verifies the Saboteur lockdown discount (50-15=35) via the same helper the
# cast and the miss-refund use — the refund previously paid back the full
# GH_LOCK_COST regardless of what was charged (energy exploit on miss).
exec tests/helpers/autostart_test.sh \
    --autostart \
    --startwave 1 \
    --timeout 60 \
    --extra-args "+set g_neonwave_ghost 1 +set g_ghost_loadout 1 +set g_ghost_locktest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1" \
    --expected 'Ghost: .* ENERGY=70 (loadout 1)' \
    --expected 'Ghost: LOCK cost=35 cd=20000 (loadout 1)' \
    "$@"
