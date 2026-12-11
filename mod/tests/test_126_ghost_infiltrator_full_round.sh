#!/bin/sh
# Test 126: full Infiltrator round, wave 1 -> victory (headless smoke)
#
# Ghost kit Infiltrator (loadout 0), autokill clears the drones and fastbreak
# shortens the break windows so a complete round stays fast. The run stops at
# "All waves cleared" instead of waiting for the timeout, because the server
# keeps looping new rounds after victory.
#
# Markers: kit spawn, wave-8 Detector + turret, and the final victory.
exec tests/helpers/autostart_test.sh \
    --autostart \
    --startwave 1 \
    --timeout 120 \
    --expect-exit "All waves cleared" \
    --extra-args "+set g_neonwave_ghost 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1" \
    --expected "Ghost: kit ENERGY=80 (loadout 0)" \
    --expected "DETECTOR turret (wave 8)" \
    --expected "All waves cleared" \
    "$@"