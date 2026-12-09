#!/bin/sh
# Test 127: per-wave Ghost stats (GhostStats / GhostWave lines in games.log)
#
# g_ghost_statstest 1 runs a fixed scripted wave through the same accounting
# and format code as the live hooks, so the probe line is exact. The real
# waves (autokill + fastbreak) log a GhostWave header at every clear; the
# headless server has no human Ghost, so ghosts=0.
exec tests/helpers/autostart_test.sh \
    --autostart \
    --startwave 1 \
    --timeout 45 \
    --extra-args "+set g_neonwave_ghost 1 +set g_ghost_loadout 1 +set g_ghost_statstest 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1" \
    --expected "GhostStats: wave=3 result=cleared client=0 kit=1 time=110 t_cloak=30 t_cap=10 e_avg=34 e_min=0 kills=2 deaths=1 shots=4 hits=3" \
    --expected "GhostWave: wave=1 result=cleared ghosts=0" \
    "$@"
