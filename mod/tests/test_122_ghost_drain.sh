#!/bin/sh
# Test 122: Ghost cloak drain CVar
# CVars: ghost 1, g_ghost_drain_amt 10, autostart, failrun
# Erwünschte Marker: kit ENERGY=80 (loadout 0), kit drain=10/s regen=4/s max=100
# Anti-Patterns: keine Fatal-Warnung
#
# Verifies the cloak drain is tunable via g_ghost_drain_amt (default 5/s)
# without a QVM rebuild — the value read by GH_ReadCvars is the same static
# the frame-loop drain and the HUD cloak-left estimate use.
exec tests/helpers/autostart_test.sh \
    --autostart \
    --startwave 1 \
    --timeout 60 \
    --extra-args "+set g_neonwave_ghost 1 +set g_ghost_drain_amt 10 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1" \
    --expected 'Ghost: kit ENERGY=80 (loadout 0)' \
    --expected 'Ghost: kit drain=10/s regen=4/s max=100' \
    "$@"
