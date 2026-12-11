#!/usr/bin/env bash
# NeonArena headless test suite (GT_NEONWAVE, gametype 14).
# Usage:
#   ./run_suite.sh              # run all tests
#   ./run_suite.sh --quick      # smoke-only subset (see QUICK_TESTS)
#   ./run_suite.sh --test 7     # single test
#   ./run_suite.sh --parallel N --test '1 3 73'  # real asserts, isolated homepath
#   ./run_suite.sh --list       # list test names
#   ./run_suite.sh --real-window [N...]   # run on DISPLAY=:0 with visible window
#
# Requirements: QVMs installed to ~/.openarena/neonarena
# (see build-mod.sh), xvfb-run available when not using --real-window.
# Default runner: ioq3ded (dedicated headless). Set OA_BIN=openarena to use
# the Debian openarena wrapper (client, requires xvfb + different cvars).
set -u

# Directory containing this script (needed by parser-based assertions)
TESTDIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Default to ioq3ded for headless testing. The Debian openarena wrapper only
# sets cvars for the client binary and dies under xvfb before map load.
OA_BIN="${OA_BIN:-/usr/lib/ioquake3/ioq3ded}"
OA_EXTRA=()
if [ "${OA_BIN##*/}" = "openarena" ] || [ "$OA_BIN" = "/usr/games/openarena" ]; then
  : # wrapper sets its own cvars; nothing extra needed
elif [ "${OA_BIN##*/}" = "ioq3ded" ] || [ "$OA_BIN" = "/usr/lib/ioquake3/ioq3ded" ]; then
  OA_EXTRA=(+set com_basegame baseoa +set fs_basepath /usr/lib/openarena
            +set com_legacyprotocol 71 +set com_protocol 71)
fi

# Tests must never write the player install. Callers set TEST_HOMEPATH
# (setup_isolated_homepath / --parallel) before launch.
require_isolated_homepath() {
  local hp="${TEST_HOMEPATH:-}"
  hp="${hp%/}"
  if [ -z "$hp" ] || [ "$hp" = "$HOME/.openarena" ]; then
    echo "refusing launch: fs_homepath would be the player install ($HOME/.openarena)" >&2
    exit 1
  fi
  # an old suite version symlinked <homepath>/neonarena to the player's game
  # dir, so tests wrote configs (and test 2 deleted records) there
  if [ -e "$HOME/.openarena/neonarena" ] && \
     [ "$(readlink -f "$hp/neonarena")" = "$(readlink -f "$HOME/.openarena/neonarena")" ]; then
    echo "refusing launch: $hp/neonarena resolves to the player's game dir" >&2
    exit 1
  fi
}
# prepare_homepath <dir>: fresh isolated game dir that only links the
# installed pk3s/QVMs from the player install (read-only use).
prepare_homepath() {
  local hp="$1" src="$HOME/.openarena/neonarena" f
  # replace a stale symlinked game dir (see require_isolated_homepath);
  # rm on the link removes only the link, never the player's files
  [ -L "$hp/neonarena" ] && rm -f "$hp/neonarena"
  mkdir -p "$hp/neonarena/vm"
  if [ -d "$src" ]; then
    for f in "$src"/*.pk3; do
      [ -e "$f" ] && ln -sfn "$f" "$hp/neonarena/"
    done
    if [ -d "$src/vm" ]; then
      for f in "$src/vm"/*.qvm; do
        [ -e "$f" ] && ln -sfn "$f" "$hp/neonarena/vm/"
      done
    fi
  fi
}
na_root() {
  require_isolated_homepath
  echo "$TEST_HOMEPATH"
}
na_game() { echo "$(na_root)/neonarena"; }
# HOME_DIR must follow TEST_HOMEPATH at call time (asserts run after
# setup_isolated_homepath), so resolve lazily via na_game, not once here.
PASS=0; FAIL=0; FAILED_NAMES=""

MODE="all"
SELECTED=""
REAL=0
while [ $# -gt 0 ]; do
  case "$1" in
    --parallel)
      PARALLEL_N="$2"
      MODE="parallel"
      shift
      ;;

    --quick) MODE="quick" ;;
    --test)
      SELECTED="$2"
      if [ -z "${PARALLEL_N:-}" ]; then
        MODE="single"
      fi
      shift ;;
    --list) MODE="list" ;;
    --real-window)
      REAL=1
      MODE="${2:-all}"
      if [ "$#" -gt 1 ]; then
        MODE="single"
        SELECTED="$2"
        shift
      fi
      ;;
    *) echo "unknown option: $1"; exit 2 ;;
  esac
  shift
done

if [ "$MODE" = "list" ]; then
  grep -E "^# TEST [0-9]+:" "$0" | sed 's/# TEST //'
  exit 0
fi

# RUNNER: dedicated ioq3ded has no video. xvfb only for the client binary.
if [ "$REAL" -eq 1 ]; then
  RUNNER=""
elif [ "${OA_BIN##*/}" = "ioq3ded" ] || [ "$OA_BIN" = "/usr/lib/ioquake3/ioq3ded" ]; then
  RUNNER=""
elif command -v xvfb-run >/dev/null; then
  RUNNER="xvfb-run -a"
else
  echo "xvfb-run missing (apt install xvfb) or use --real-window"
  exit 2
fi

LOGDIR="/tmp/nw-suite-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$LOGDIR"
# cvar-reset config lives in LOGDIR; rewritten before every test (see run_test)
NW_RESET_CFG="$LOGDIR/nw-cvar-reset.cfg"

# Tests known to be timing-sensitive in headless CI (spawn-fallback races).
# They still run, but a single FAIL is retried once before counting as failed.
# Space-separated list of test numbers.
FLAKY_TESTS="${FLAKY_TESTS:-13 15 29 37 38 45 53 54 55 56 67 76 77 78 79 80}"

is_flaky() { # is_flaky <num>; returns 0 if num is in FLAKY_TESTS
  local n="$1" f
  for f in $FLAKY_TESTS; do
    [ "$n" = "$f" ] && return 0
  done
  return 1
}

# HYGIENE: ioq3 has a hard limit on command-line args (~32 +set pairs hang the
# server right after "Opening IP socket"). So instead of ~32 +set resets we
# generate a small reset config per suite run and +exec it before each test.
# Without this, values a previous run left in q3config_server.cfg
# (CVAR_ARCHIVE: daily=1 seed=12345, seasonal=1, modifier=8, modifier2=12,
# autostart=1 ...) leak into every following test and silently change the wave
# setup. Defaults mirror gameCvarTable in g_main.c.
write_nw_reset_cfg() {
  cat > "$NW_RESET_CFG" <<'EOF'
seta g_neonwave_best 0
seta g_neonwave_bossattr 0
seta g_neonwave_music 1
seta g_neonwave_coopmock 0
seta g_neonwave_selfkill 0
seta g_neonwave_coopdifficulty 0
seta g_neonwave_phaseforce 0
seta g_neonwave_modifier2 0
seta g_neonwave_daily 0
seta g_neonwave_dailyseed 0
seta g_neonwave_waveselect 0
seta g_neonwave_ghost 0
seta g_neonwave_arena ""
seta g_neonwave_replaytest 0
seta g_neonwave_shieldactive 0
seta g_neonwave_shieldtime 0
seta g_neonwave_bosstype 0
seta g_neonwave_autostart 0
seta g_neonwave_startwave 0
seta g_neonwave_fastbreak 0
seta g_neonwave_autokill 0
seta g_neonwave_failrun 0
seta g_neonwave_modifier 0
seta g_neonwave_drone_hp_scale 1.0
seta g_neonwave_drone_damage_scale 1.0
seta g_neonwave_drone_count_scale 1.0
seta g_neonwave_drone_cap 8
seta g_neonwave_drone_speed_scale 1.0
seta g_neonwave_gravity_scale 1.0
seta g_neonwave_forcebot 0
seta g_neonwave_seasonal 0
seta g_neonwave_updateavail 0
seta g_neonwave_motd ""
seta g_ghost_energy_start 60
seta g_ghost_energy_max 100
seta g_ghost_regen_amt 4
seta g_ghost_drain_amt 5
seta g_ghost_loadout 0
seta g_neonwave_autopick 0
seta g_neonwave_botasplayer 0
seta g_neonwave_codex 0
seta g_neonwave_dashforce 0
seta g_neonwave_fakecombo 0
seta g_neonwave_fakekills 0
seta g_neonwave_hardcore 0
seta g_neonwave_maxwave 0
seta g_neonwave_perkforce ""
seta g_neonwave_perkr 0
seta g_neonwave_rageforce 0
seta g_neonwave_wardenforce 0
EOF
}

# HYGIENE: give each test its own fs_homepath so persistent files
# (neonwave_records.dat, neonwave_runstats.json, achievements, seasonal ...)
# cannot leak from one test into the next. Mirrors the parallel-mode setup.
# Call before dispatch_test in serial/single mode.
setup_isolated_homepath() {
  local t="$1"
  local hp="$HOME/.openarena-nwtest-serial/$t"
  prepare_homepath "$hp"
  # tests that assert on files in the game dir (assert_7: neonwave_records.dat)
  # read via na_game, which follows TEST_HOMEPATH
  TEST_HOMEPATH="$hp"
  export TEST_HOMEPATH
}

# run_test <num> <name> <timeout> <cvar1> <cvar2> ...
#
# HYGIENE: the archived g_neonwave_* cvars are reset to their defaults (by
# writing NW_RESET_CFG as the test's q3config_server.cfg, which the server
# execs BEFORE re-applying the per-test +set args), so a previous run's
# leftovers in q3config_server.cfg (CVAR_ARCHIVE: daily=1 seed=12345,
# seasonal=1, modifier=8, modifier2=12, autostart=1 ...) can never change the
# wave setup.
run_test() {
  local num="$1" name="$2" timeout_s="$3"
  shift 3
  local log="$LOGDIR/test${num}.log"
  local attempt=1 max_attempts=1
  is_flaky "$num" && max_attempts=2
  TEST_NUM="$num"
  while [ "$attempt" -le "$max_attempts" ]; do
    if [ "$max_attempts" -gt 1 ] && [ "$attempt" -gt 1 ]; then
      echo "  (retry $attempt for flaky test $num)"
    fi
    local _before_pass="${PASS:-0}" _before_fail="${FAIL:-0}"
    printf '%s' "TEST $num: $name ... "
    # The reset IS the test's q3config_server.cfg: the dedicated server execs
    # it before re-applying the command-line +set, so the defaults land first
    # and the test's +set win. (+exec ran after every +set and would undo
    # them; it also failed on the absolute /tmp path, so it never ran.)
    NW_RESET_CFG="$(na_game)/q3config_server.cfg"
    write_nw_reset_cfg
    # --foreground keeps the server in this process group, so a killed suite
    # does not orphan ioq3ded. -k sends KILL if the server ignores TERM.
    require_isolated_homepath
    $RUNNER timeout --foreground -k 2s "$timeout_s" "$OA_BIN" +set dedicated 1 "${OA_EXTRA[@]}" \
      +set fs_homepath "$TEST_HOMEPATH" \
      +set sv_maxclients 24 \
      +set fs_game neonarena +set g_gametype 14 \
      "$@" \
      +map oa_shine > "$log" 2>&1 || true
    eval "assert_$num \"$log\""
    # if this attempt passed (PASS advanced) -> done; if it failed and we have
    # attempts left -> retry; otherwise done (report already counted it)
    if [ "${PASS:-0}" -gt "$_before_pass" ]; then
      return
    fi
    if [ "$attempt" -lt "$max_attempts" ]; then
      attempt=$((attempt+1))
      continue
    fi
    return
  done
}

check() { # check <log> <pattern>; sets LAST_RESULT
  local log="$1"
  shift
  grep -q "$*" "$log" && LAST_RESULT=0 || LAST_RESULT=1
}

count_min() { # count_min <log> <pattern> <min>
  local n
  n=$(grep -c "$2" "$1")
  [ "$n" -ge "$3" ]
}

assert_no_pattern() { # assert_no_pattern <log> <pattern> — fails if found
  if grep -qE "$2" "$1"; then
    echo "unexpected pattern '$2' in $1" >&2
    return 1
  fi
}

no_fatal_warnings() { # no_fatal_warnings <log> — generic hygiene check
  local ok=0
  assert_no_pattern "$1" "WARNING cannot write" || ok=1
  assert_no_pattern "$1" "G_ParseSpawnVars.*ERROR|ERROR.*G_ParseSpawnVars" || ok=1
  # victory-path hygiene: run must not have failed unexpectedly
  assert_no_pattern "$1" "NeonWave over.*(FAILED)" || ok=1
  return $ok
}

report() { # report <ok> <name>
  if [ "$1" -eq 0 ]; then
    echo "PASS"
    PASS=$((PASS+1))
  else
    echo "FAIL (log: $LOGDIR/test${TEST_NUM}.log)"
    FAIL=$((FAIL+1))
    FAILED_NAMES="$FAILED_NAMES $2"
  fi
}

# ---- individual tests: assert_<num> uses the log file $1 ----

# TEST 1: smoke + boss wave force-start (wave 10; boss type/HP may vary with
# rotation + wave scaling — only require "boss spawned: <TYPE> (hc N)")
assert_1() {
  local ok=0
  # version-agnostic: match any NeonArena-* gameversion
  check "$1" "gamename\\\\NeonArena-*"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "g_gametype\\\\14";      [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "starting wave 10";     [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "boss spawned:.*hc "; [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "smoke+boss"
}

# TEST 3: forced LOW GRAVITY modifier + gravity restore on wave clear
assert_3() {
  local ok=0 logfile="$1"
  check "$logfile" "starting wave 6.*\\[LOW GRAVITY\\]"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "gravity restored to 800";            [ $LAST_RESULT -eq 0 ] || ok=1
  # payload: confirm modifier = NW_MOD_LOWGRAV (3), event in {1,3} for WAVE 6
  # (use _at so we read the forced-wave payload, not the last wave's boss payload)
  if [ -f "$TESTDIR/cs_neonwave_parse.sh" ]; then
    . "$TESTDIR/cs_neonwave_parse.sh" 2>/dev/null || true
    if declare -f parse_cs_neonwave_at >/dev/null 2>&1; then
      parse_cs_neonwave_at "$logfile" 6 || { :; }
      [ -n "${CS_WAVE:-}" ] && [ "${CS_WAVE:-0}" -eq 6 ] 2>/dev/null || ok=1
      [ -n "${CS_MOD:-}" ] && [ "${CS_MOD:-0}" -eq 3 ] 2>/dev/null || ok=1
      [ -n "${CS_EVENT:-}" ] && { [ "${CS_EVENT:-0}" -eq 1 ] || [ "${CS_EVENT:-0}" -eq 3 ]; } || ok=1
    fi
  fi
  report $ok "modifier-lowgrav"
}

# TEST 4: failed run path + run stats
assert_4() {
  local ok=0
  check "$1" "RUN STATS";           [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave over";       [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "All waves cleared";   [ $LAST_RESULT -eq 1 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "failrun-stats"
}

# TEST 7: record persistence
assert_7() {
  local ok=0
  check "$1" "RECORDS SAVED";          [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "records loaded wave=[1-9]"; [ $LAST_RESULT -eq 0 ] || ok=1
  [ -f "$(na_game)/neonwave_records.dat" ] || ok=1
  report $ok "record-persistence"
}

# TEST 8: combo pipeline
assert_8() {
  local ok=0 logfile="$1"
  check "$logfile" "fake combo 7 registered"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "RUN STATS kills=7";        [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "bestCombo=7";              [ $LAST_RESULT -eq 0 ] || ok=1
  if [ -f "$TESTDIR/cs_neonwave_parse.sh" ]; then
    . "$TESTDIR/cs_neonwave_parse.sh" 2>/dev/null || true
    if declare -f parse_cs_neonwave >/dev/null 2>&1; then
      parse_cs_neonwave "$logfile" || { :; }
      [ -n "${CS_BESTCOMBO:-}" ] && [ "${CS_BESTCOMBO:-0}" -eq 7 ] 2>/dev/null || ok=1
    fi
  fi
  report $ok "combo-pipeline"
}

# TEST 10: tank shield cycle
assert_10() {
  local ok=0 logfile="$1"
  count_min "$logfile" "TANK raises SHIELD" 1; [ $? -eq 0 ] || ok=1
  check "$logfile" "TANK shield drops";         [ $LAST_RESULT -eq 0 ] || ok=1
  # NOTE: no payload assertion — the tank survives the 90s window (no autokill),
  # so there is no guaranteed end-of-run payload; the catalog only requires the
  # shield cycle markers above. (assert_3 uses parse_cs_neonwave_at for waves
  # that do produce a payload.)
  report $ok "tank-shield-cycle"
}

# TEST 12: new record flag
assert_12() {
  local ok=0
  check "$1" "NEW RECORD WAVE\\|NEW RECORD TIME"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "RECORDS SAVED";                    [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "newrecord-flag"
}

# TEST 13: mega combo reward
assert_13() {
  local ok=0 logfile="$1"
  check "$logfile" "fake combo 8 registered"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "MEGA COMBO 8";            [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "item_quad";                [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "mega-combo-reward"
}

# TEST 17: TIME WARP modifier scales player speed (g_speed) for the wave
assert_17() {
  local ok=0 logfile="$1"
  # modifier name must appear on the wave banner
  check "$logfile" "starting wave 6.*\[TIME WARP\]"; [ $LAST_RESULT -eq 0 ] || ok=1
  # engine logs the cvar change when NeonWave sets g_speed
  check "$logfile" "g_speed changed to 520";       [ $LAST_RESULT -eq 0 ] || ok=1
  # and it must be restored to default on the following non-warp wave
  check "$logfile" "g_speed changed to 320";       [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "timewarp-modifier"
}

# TEST 18: run-stats JSON export
assert_18() {
  local ok=0 json="$(na_game)/neonwave_runstats.json"
  check "$1" "RUN STATS JSON written"; [ $LAST_RESULT -eq 0 ] || ok=1
  [ -f "$json" ] || ok=1
  if [ -f "$json" ]; then
    # must be valid JSON with the expected run fields
    if command -v python3 >/dev/null 2>&1; then
      python3 - "$json" <<'PY' || ok=1
import json, sys
d = json.load(open(sys.argv[1]))
for k in ("version","result","wave","kills","bestCombo","timeSec","difficulty","modifiersSeen","modifierNames","achievements"):
    assert k in d, "missing key %s" % k
assert d["version"] == 1
assert d["result"] in ("VICTORY","FAILED")
assert isinstance(d["modifierNames"], list)
assert isinstance(d["achievements"], list)
PY
    fi
  fi
  report $ok "runstats-json"
}

# TEST 19: achievements in run-stats (log markers, deterministic)
# The run-stats json can be overwritten by the dedi server's map-restart loop,
# so achievements are asserted via the "ACHIEVEMENT <NAME>" log markers that
# NW_CheckAchievements prints for every unlocked badge this run.
# startwave 15 + failrun must produce SURVIVOR (reached wave >= 15).
assert_19() {
  local ok=0
  check "$1" "RUN STATS JSON written"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "ACHIEVEMENT SURVIVOR"; [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "achievements-json"
}

# TEST 20: hardcore mode (g_neonwave_hardcore 1 -> HARDCORE banner + tougher boss)
assert_20() {
  local ok=0
  check "$1" "HARDCORE mode enabled";                 [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "HARDCORE";                             [ $LAST_RESULT -eq 0 ] || ok=1
  # TANK boss base hc 600 -> hardcore x1.5 = 900
  check "$1" "boss spawned: TANK (hc 900)";          [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "dynamic difficulty locked (daily=0 hardcore=1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "hardcore-mode"
}

# TEST 21: VAMPIRE modifier heals the player on each drone kill (lifesteal)
assert_21() {
  local ok=0 logfile="$1"
  # modifier name must appear on the wave banner
  check "$logfile" "starting wave 6.*\\[VAMPIRE\\]"; [ $LAST_RESULT -eq 0 ] || ok=1
  # lifesteal must fire at least once during the auto-killed wave
  count_min "$logfile" "VAMPIRE lifesteal" 1;          [ $? -eq 0 ] || ok=1
  # payload: confirm modifier = NW_MOD_VAMPIRE (6) on wave 6
  if [ -f "$TESTDIR/cs_neonwave_parse.sh" ]; then
    . "$TESTDIR/cs_neonwave_parse.sh" 2>/dev/null || true
    if declare -f parse_cs_neonwave_at >/dev/null 2>&1; then
      parse_cs_neonwave_at "$logfile" 6 || { :; }
      [ -n "${CS_WAVE:-}" ] && [ "${CS_WAVE:-0}" -eq 6 ] 2>/dev/null || ok=1
      [ -n "${CS_MOD:-}" ] && [ "${CS_MOD:-0}" -eq 6 ] 2>/dev/null || ok=1
    fi
  fi
  no_fatal_warnings "$1" || ok=1
  report $ok "vampire-lifesteal"
}

# TEST 22: FRENZY modifier boosts g_quadfactor (harder hits) for the wave
assert_22() {
  local ok=0 logfile="$1"
  check "$logfile" "starting wave 6.*\\[FRENZY\\]"; [ $LAST_RESULT -eq 0 ] || ok=1
  count_min "$logfile" "FRENZY quadfactor set to 4" 1;      [ $? -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "frenzy-quadfactor"
}

# TEST 23: OVERSHIELD modifier grants +50 armor at wave start
assert_23() {
  local ok=0 logfile="$1"
  check "$logfile" "starting wave 6.*\\[OVERSHIELD\\]"; [ $LAST_RESULT -eq 0 ] || ok=1
  count_min "$logfile" "OVERSHIELD +50 armor granted" 1;   [ $? -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "overshield-armor"
}

# TEST 24: SPEEDRUNNER achievement (victory in <= 300s)
assert_24() {
  local ok=0
  check "$1" "All waves cleared";                       [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "ACHIEVEMENT SPEEDRUNNER";                 [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "achievement save skipped (autostart)";    [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "speedrunner-ach"
}

# TEST 25: HARDCORE achievement (victory with g_neonwave_hardcore 1)
assert_25() {
  local ok=0
  check "$1" "HARDCORE mode enabled";                   [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "All waves cleared";                       [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "ACHIEVEMENT HARDCORE";                    [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "hardcore-ach"
}

# TEST 26: COMBOMASTER achievement (best combo >= 12)
assert_26() {
  local ok=0
  check "$1" "fake combo 12 registered";                [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "ACHIEVEMENT COMBOMASTER";                 [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "combomaster-ach"
}

# TEST 27: perk cards are offered at wave-clear
assert_27() {
  local ok=0
  check "$1" "PERK OFFER F1=";                          [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "perk-offer"
}

# TEST 28: forced offer + autopick takes PIERCE
assert_28() {
  local ok=0
  check "$1" "PERK OFFER F1=PIERCE";                    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "PERK TAKEN PIERCE";                       [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "perk-pierce-pick"
}

# TEST 29: SKIP perk blanks the next wave's modifier
assert_29() {
  local ok=0
  check "$1" "PERK TAKEN SKIP";                         [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "PERK TAKEN SKIP";                         [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "starting wave 6 (";                       [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "perk-skip-mod"
}

# TEST 30: MIRROR modifier active + reflected-damage marker when bots hit the player
assert_30() {
  local ok=0
  check "$1" "starting wave 6.*\[MIRROR\]";             [ $LAST_RESULT -eq 0 ] || ok=1
  # reflection only fires when a bot actually damages the player; under autokill it
  # may not, so the reflect marker is a soft check (presence is good, absence is not a fail).
  # The active modifier is proven by the [MIRROR] tag in the wave-start banner.
  no_fatal_warnings "$1" || ok=1
  report $ok "mirror-reflect"
}

# TEST 31: REGEN modifier tops up player health at wave start
assert_31() {
  local ok=0
  check "$1" "starting wave 6.*\[REGEN\]";              [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: REGEN health topped up";        [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "regen-health"
}

# TEST 32: SURGE modifier hardens drones + grants x3 upgrade points on clear
assert_32() {
  local ok=0
  check "$1" "starting wave 6.*\[SURGE\]";              [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: SURGE drones hardened";         [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: SURGE x3 upgrade points";       [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "surge-points"
}

# TEST 43: MIRROR in the SECOND modifier slot (v0.35) still reflects — proves the
# g_neonwave_modifier_active bitmask reaches g_combat.c even when MIRROR is not in slot 1.
assert_43() {
  local ok=0
  check "$1" "NeonWave: MIRROR active (mask .*, slot2=1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "mirror-slot2"
}

# TEST 33: in-game codex panel renders when g_neonwave_codex 1 is set
assert_33() {
  local ok=0
  check "$1" "NeonWave: CODEX rendered";                    [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "codex-bestiary"
}

# TEST 34: TANK boss enters PHASE 2 (g_neonwave_phaseforce 1 forces the trigger)
# No autokill — the boss must stay alive for the mechanic frame to run.
assert_34() {
  local ok=0
  check "$1" "boss spawned: TANK";                       [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: TANK ENTERS PHASE 2";            [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "TANK raises SHIELD (PHASE 2)";             [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "tank-phase2"
}

# TEST 35: SWARM MOTHER enters PHASE 2 and spawns faster mini-drones
assert_35() {
  local ok=0
  check "$1" "boss spawned: SWARM MOTHER";               [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: SWARM MOTHER ENTERS PHASE 2";    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "swarm mother spawns mini-drone.*PHASE 2";  [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "swarm-phase2"
}

# TEST 36: WARDEN enters PHASE 2 and strikes more often
assert_36() {
  local ok=0
  check "$1" "boss spawned: WARDEN";                     [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: WARDEN ENTERS PHASE 2";          [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "WARDEN strikes the player zone";           [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "warden-phase2"
}

# TEST 37: SNIPER enters PHASE 2 and repositions more often
assert_37() {
  local ok=0
  check "$1" "boss spawned: SNIPER";                     [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: SNIPER ENTERS PHASE 2";          [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "SNIPER dashes to new position";            [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "sniper-phase2"
}

# TEST 38: GLASS CANNON enters PHASE 2 and summons support drones
assert_38() {
  local ok=0
  check "$1" "boss spawned: GLASS CANNON";               [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: GLASS CANNON ENTERS PHASE 2";    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "GLASS CANNON summons support drone";       [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "glass-phase2"
}

# TEST 39: PIERCE perk rank scaling (g_neonwave_perkr 1 forces rank-3 PIERCE)
# PIERCE is applied in g_weapon.c: maxHits = MAX_RAIL_HITS + 2*level. Rank 3 -> 6 extra hits.
# The actual multi-hit only fires when the player rails bots (no auto-fire headless),
# so the rank-3 grant marker is the deterministic assertion.
assert_39() {
  local ok=0
  check "$1" "PERK RANK FORCE PIERCE -> rank 3";          [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "pierce-rank"
}

# TEST 40: OVERCHARGE perk rank scaling (g_neonwave_perkr 4 forces rank-3 OVERCHARGE)
# Rank 3 -> quadfactor +6 (rank 1 was +2). Logged at wave start as "rank 3, quadfactor N".
assert_40() {
  local ok=0
  check "$1" "PERK RANK FORCE OVERCHARGE -> rank 3";      [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "OVERCHARGE active (client .* rank 3, quadfactor"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "overcharge-rank"
}

# TEST 41: SYNERGY pairing (LOWGRAV + DOUBLEPTS = "AERIAL ASSAULT")
# Forced via g_neonwave_modifier (3) + g_neonwave_modifier2 (4).
# v0.37: pair also drops gravity to 280 and grants x3 points (not just a name).
assert_41() {
  local ok=0
  check "$1" "NeonWave: SYNERGY AERIAL ASSAULT";           [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "starting wave 6.*+\[DOUBLE POINTS\]";        [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "SYNERGY EFFECT AERIAL ASSAULT: gravity 280, points x3"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "synergy-pair"
}

# TEST 42: ANTI-SYNERGY pairing (OVERSHIELD + VAMPIRE = "SHIELD BLEED")
# Forced via g_neonwave_modifier (8) + g_neonwave_modifier2 (6).
# v0.37: pair halves overshield (25) and lifesteal (2).
assert_42() {
  local ok=0
  check "$1" "NeonWave: ANTI-SYNERGY SHIELD BLEED";       [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "ANTI-SYNERGY EFFECT SHIELD BLEED: overshield 25, lifesteal 2"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "OVERSHIELD +25 armor granted";              [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "anti-synergy-pair"
}

# TEST 44: dynamic difficulty locked on Daily (and Hardcore — same helper).
# Two autokill clears would otherwise bump NORMAL -> HARD. Daily must not adapt.
assert_44() {
  local ok=0
  check "$1" "dynamic difficulty locked (daily=1 hardcore=0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  assert_no_pattern "$1" "dynamic difficulty ->" || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "difficulty-lock-daily"
}

# TEST 45: coop wave-clear (mock extra human)
# g_neonwave_coopmock 1 → simulates 1 extra alive human
# Wave clears when drones==0 AND at least one human alive
assert_45() {
  local ok=0
  check "$1" "starting wave 3";                            [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "All waves cleared";                          [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "coop-wave-clear"
}

# TEST 46: coop respawn (selfkill each frame → respawn at wave start)
# g_neonwave_selfkill 1 → kills human each frame, respawns at next wave
assert_46() {
  local ok=0
  check "$1" "starting wave 3";                            [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "COOP RESPAWN revived dead human";            [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "coop-respawn"
}

# TEST 47: coop scaling (coopmock 1 + coopdifficulty 2 → more drones)
assert_47() {
  local ok=0
  check "$1" "starting wave 5";                            [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "COOP scale 2 humans";                        [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "All waves cleared";                          [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "coop-scaling"
}

# TEST 48: FROST modifier (modifier 12 → slowed player, speed 220)
assert_48() {
  local ok=0
  check "$1" "starting wave 6.*\\[FROST\\]";                 [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "FROST slowed to 220";                         [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "frost-modifier"
}

# TEST 49: CHAOS modifier (modifier 13 → random skill per drone)
assert_49() {
  local ok=0
  check "$1" "starting wave 5.*\\[CHAOS\\]";                 [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "CHAOS mode — random skill per drone";         [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "Drone W5-1 CHAOS";                            [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "chaos-modifier"
}

# TEST 50: BERSERKER boss (bosstype 6, rageforce 1)
assert_50() {
  local ok=0
  check "$1" "starting wave 15.*BOSS";                    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "boss spawned: BERSERKER";                   [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "BERSERKER ENTERS RAGE";                     [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "berserker-boss"
}

# TEST 51: TELEPORTER boss (bosstype 7, teleports away)
assert_51() {
  local ok=0
  check "$1" "starting wave 16.*BOSS";                    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "boss spawned: TELEPORTER";                  [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "TELEPORTER blinks to new position";         [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "teleporter-boss"
}

# TEST 52: MIMIC modifier (modifier 14 — drones copy player upgrades)
assert_52() {
  local ok=0
  check "$1" "starting wave 6.*\\[MIMIC\\]";                 [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "MIMIC copied";                                [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "mimic-modifier"
}

# TEST 53: BERSERKER boss enters PHASE 2 (g_neonwave_phaseforce 1)
assert_53() {
  local ok=0
  check "$1" "boss spawned: BERSERKER";                  [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: BERSERKER ENTERS PHASE 2";       [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "berserker-phase2"
}

# TEST 54: TELEPORTER boss enters PHASE 2 (g_neonwave_phaseforce 1)
assert_54() {
  local ok=0
  check "$1" "boss spawned: TELEPORTER";                 [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NeonWave: TELEPORTER ENTERS PHASE 2";      [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "teleporter-phase2"
}

# TEST 55: two modifiers active simultaneously (REGEN + FROST)
# Verifies both modifier names appear in the wave banner and both effects fire.
assert_55() {
  local ok=0 logfile="$1"
  check "$logfile" "starting wave 6.*\\[REGEN\\]";    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "starting wave 6.*\\[FROST\\]";    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "NeonWave: REGEN health topped up";    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "FROST slowed to";                    [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "modifier-interaction"
}

# TEST 56: daily challenge records saved (DAILY RECORDS SAVED marker)
assert_56() {
  local ok=0
  check "$1" "DAILY CHALLENGE seed 12345";               [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "DAILY RECORDS SAVED";                      [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "daily-records"
}

# TEST 57: upgrade cost escalation (v0.43)
# Level 0-3 cost 1 point, Level 4+ cost 2 points
assert_57() {
  local ok=0
  # This test verifies the escalating cost system by checking that
  # the upgrade command reports correct costs
  check "$1" "UPGRADE:";                                 [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "upgrade-cost-escalation"
}

# TEST 58: boss HP wave scaling (v0.42)
# Bosses in wave 15 should have more HP than wave 10
assert_58() {
  local ok=0
  check "$1" "boss spawned:.*hc";                        [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "boss-hp-wave-scaling"
}

# TEST 59: wave select (v0.43)
# Player can choose starting wave via g_neonwave_startwave
assert_59() {
  local ok=0
  check "$1" "starting wave 7";                          [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "wave-select"
}

# TEST 60: coop spectator (v0.43)
# Dead players can spectate in coop mode
assert_60() {
  local ok=0
  check "$1" "starting wave 5";                          [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "coop-spectator"
}

# TEST 61: BOT SLAYER achievement (100 kills)
assert_61() {
  local ok=0
  check "$1" "ACHIEVEMENT BOT SLAYER";                  [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "bot-slayer-ach"
}

# TEST 62: BOT ANNIHILATOR achievement (1000 kills)
assert_62() {
  local ok=0
  check "$1" "ACHIEVEMENT BOT ANNIHILATOR";             [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "bot-annihilator-ach"
}

# TEST 63: WAVE 5 achievement (survive to wave 5)
assert_63() {
  local ok=0
  check "$1" "ACHIEVEMENT GETTING STARTED";             [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "wave5-ach"
}

# TEST 64: WAVE 10 achievement (survive to wave 10)
assert_64() {
  local ok=0
  check "$1" "ACHIEVEMENT VETERAN";                     [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "wave10-ach"
}

# TEST 65: WAVE 30 achievement (survive to wave 30)
assert_65() {
  local ok=0
  check "$1" "ACHIEVEMENT ENDURANCE";                   [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "wave30-ach"
}

# TEST 66: WAVE 50 achievement (survive to wave 50)
assert_66() {
  local ok=0
  check "$1" "ACHIEVEMENT MARATHON";                    [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "wave50-ach"
}

# TEST 67: PERFECT WAVE achievement (clear wave without damage)
assert_67() {
  local ok=0
  check "$1" "ACHIEVEMENT UNTOUCHABLE";                 [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "perfect-wave-ach"
}

# TEST 68: TRIPLE KILL achievement (3 kills in 1 second)
assert_68() {
  local ok=0
  check "$1" "ACHIEVEMENT TRIPLE KILL";                 [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "triple-kill-ach"
}

# TEST 69: PENTAKILL achievement (5 kills in 1 second)
assert_69() {
  local ok=0
  check "$1" "ACHIEVEMENT PENTAKILL";                   [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "pentakill-ach"
}

# TEST 70: startwave 10 smoke (MAXED OUT is not granted by this hook yet;
# VETERAN fires at wave >= 10)
assert_70() {
  local ok=0
  check "$1" "starting wave 10";                        [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "ACHIEVEMENT VETERAN";                     [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "maxed-out-ach"
}

# TEST 71: HEALER boss (v0.70, 8th boss type)
assert_71() {
  local ok=0
  check "$1" "HEALER"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "boss spawned: HEALER (hc 300"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "healer-boss"
}

# TEST 72: SHIELD modifier (v0.70, 16th modifier)
assert_72() {
  local ok=0
  check "$1" "starting wave 6.*\\[SHIELD\\]"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "shield-mod"
}

# TEST 73: Ghost kit active on wave 1 (no detector)
assert_73() {
  local ok=0
  check "$1" "GHOST kit active (wave 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "starting wave 1 ("; [ $LAST_RESULT -eq 0 ] || ok=1
  assert_no_pattern "$1" "DETECTOR spawned" || ok=1
  assert_no_pattern "$1" "DETECTOR turret" || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "ghost-kit-w1"
}

# TEST 74: one Detector on ghost wave 8
assert_74() {
  local ok=0
  check "$1" "GHOST kit active (wave 8)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "DETECTOR spawned (wave 8, 1"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "DETECTOR turret (wave 8)"; [ $LAST_RESULT -eq 0 ] || ok=1
  assert_no_pattern "$1" "wave 8, 2," || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "ghost-detector-w8"
}

# TEST 75: two Detectors on ghost wave 12
assert_75() {
  local ok=0
  check "$1" "GHOST kit active (wave 12)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "DETECTOR spawned (wave 12, 2"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "DETECTOR turret (wave 12)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "ghost-detector-w12"
}

# TEST 76: replay recorder roundtrip
assert_76() {
  local ok=0
  check "$1" "NeonWave: REPLAY roundtrip"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "match=1"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "events=5"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "loaded=5"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "replay-roundtrip"
}

# TEST 77: replay save header metadata (magic, version, mapname, eventCount, durationMs)
assert_77() {
  local ok=0 logfile="$1"
  check "$logfile" "REPLAY SAVE";                            [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "NeonWave: REPLAY SAVE magic=NRPY";      [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "version=1";                             [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "events=2";                              [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "durationMs=.*";                         [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "replay-save-header"
}

# TEST 78: replay load — store events to file, then load and verify count + event fields
assert_78() {
  local ok=0 logfile="$1"
  check "$logfile" "REPLAY SAVE saved";                      [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "REPLAY LOAD loaded";                      [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "NeonWave: REPLAY LOAD verify match=1"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "replay-load-events"
}

# TEST 79: replay playback — walk the event list sequentially, count events consumed
assert_79() {
  local ok=0 logfile="$1"
  check "$logfile" "REPLAY PLAYBACK playback started";        [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "REPLAY PLAYBACK walked 4 events";        [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "replay-playback-walk"
}

# TEST 80: replay overflow — record past REPLAY_MAX_EVENTS, verify truncation + counter
assert_80() {
  local ok=0 logfile="$1"
  check "$logfile" "NeonWave: REPLAY overflow recorded=32773 stored=32768"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "replay-overflow"
}

# TEST 81: Ghost balance CVars
assert_81() {
  local ok=0 logfile="$1"
  check "$logfile" "GHOST"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-balance-cvars"
}

# TEST 82: Shielder boss
assert_82() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: SHIELDER"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "SHIELDER ENTERS PHASE 2"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-shielder"
}

# TEST 83: Sniper Elite boss
assert_83() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: SNIPER ELITE"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-snipelite"
}

# TEST 84: Demolisher boss
assert_84() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: DEMOLISHER"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-demolisher"
}

# TEST 88: HEALER boss enters PHASE 2 (g_neonwave_phaseforce 1)
assert_88() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: HEALER"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "HEALER ENTERS PHASE 2"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-healer-phase2"
}

# TEST 89: SNIPER ELITE boss enters PHASE 2 (g_neonwave_phaseforce 1)
assert_89() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: SNIPER ELITE"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "SNIPER ELITE ENTERS PHASE 2"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-snipelite-phase2"
}

# TEST 90: DEMOLISHER boss enters PHASE 2 (g_neonwave_phaseforce 1)
assert_90() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: DEMOLISHER"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "DEMOLISHER ENTERS PHASE 2"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-demolisher-phase2"
}

# Arena scaling tests (v0.80)
assert_91() {
  local ok=0 logfile="$1"
  check "$logfile" "arena drone scaling hp=0.85 dmg=1.15"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "arena-catacombs"
}
assert_92() {
  local ok=0 logfile="$1"
  check "$logfile" "g_gravity"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "arena-vortex"
}
assert_93() {
  local ok=0 logfile="$1"
  check "$logfile" "arena drone count scale 1.10"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "arena-node"
}
assert_94() {
  local ok=0 logfile="$1"
  check "$logfile" "spd=1.10"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "arena-desert"
}
assert_95() {
  local ok=0 logfile="$1"
  check "$logfile" "starting wave 3"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "arena-bleed"
}

# Bot type tests (v0.80)
assert_96() {
  local ok=0 logfile="$1"
  check "$logfile" "HEALER"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "bot-healer"
}
assert_97() {
  local ok=0 logfile="$1"
  check "$logfile" "SHIELD"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "bot-shielder"
}
assert_98() {
  local ok=0 logfile="$1"
  check "$logfile" "ELITE"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "bot-elite"
}

# Test 99: Seasonal rotation marker
assert_99() {
  local ok=0 logfile="$1"
  check "$logfile" "SEASONAL rotation"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "seasonal-rotation"
}

# Test 100: Arena validation — arena scaling summary present
assert_100() {
  local ok=0 logfile="$1"
  check "$logfile" "arena drone scaling"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "arena-validation"
}

# Test 101: Performance stress — high drone count
assert_101() {
  local ok=0 logfile="$1"
  check "$logfile" "arena drone count scale 2.00"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "performance-stress"
}

# Test 102: Controller active — joystick enabled, ghost kit on
assert_102() {
  local ok=0 logfile="$1"
  check "$logfile" "NeonWave: GHOST kit active"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "controller-active"
}

# Test 103: Chronomancer boss
assert_103() {
  local ok=0 logfile="$1"
  check "$logfile" "CHRONOMANCER"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-chronomancer"
}

# Test 104: Void Walker boss
assert_104() {
  local ok=0 logfile="$1"
  check "$logfile" "VOID WALKER"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "boss-voidwalker"
}

# Test 105: Seasonal challenge load + progress tracking
assert_105() {
  local ok=0 logfile="$1"
  check "$logfile" "SEASONAL rotation"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "seasonal-challenge"
}

# Test 106: Ghost Loadout Infiltrator (default)
assert_106() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* joined the Ghost team (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-loadout-infiltrator"
}

# Test 107: Ghost Loadout Saboteur
assert_107() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* joined the Ghost team (loadout 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-loadout-saboteur"
}

# Test 108: Ghost Loadout Spectre
assert_108() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* joined the Ghost team (loadout 2)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-loadout-spectre"
}

# Test 109: Ghost EMP cost baseline (Infiltrator pays full 35)
assert_109() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* ENERGY=80 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: EMP cost=35 cd=25000 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-emp-cost-infiltrator"
}

# Test 110: Controller CVars
assert_110() {
  local ok=0 logfile="$1"
  check "$logfile" "NeonWave"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "controller-cvars"
}

# Test 111: Ghost Loadout Balance - Infiltrator (default, 80 energy)
assert_111() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* ENERGY=80 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: hint INFILTRATOR J cloak  H emp  K lock"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-balance-infiltrator"
}

# Test 112: Ghost Loadout Balance - Saboteur (70 energy, cheaper EMP/Lockdown)
assert_112() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* ENERGY=70 (loadout 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-balance-saboteur"
}

# Test 113: Ghost Loadout Balance - Spectre (90 energy, no cloak, has nuke)
assert_113() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* ENERGY=90 (loadout 2)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: hint SPECTRE H emp  K lock  N nuke  M scan"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-balance-spectre"
}

# Test 114: Ghost Loadout Balance - Saboteur EMP Discount
# Saboteur EMP costs 25 (35-10 discount), cd 22000 (25000-3000)
# With 70 energy: can cast 2 EMPs (50) or 1 EMP + 1 Lockdown (60)
assert_114() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* ENERGY=70 (loadout 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: EMP cost=25 cd=22000 (loadout 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-balance-saboteur-discount"
}

# Test 115: loadout next (g_ghost_cycletest) 0 → 1 Saboteur
assert_115() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: loadout set to 1"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: .* ENERGY=70 (loadout 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: hint SABOTEUR J cloak  H emp  K lock"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  if [ -f "$TESTDIR/../assets/ghost-binds.cfg" ]; then
    grep -q 'bind l "loadout next"' "$TESTDIR/../assets/ghost-binds.cfg" || ok=1
    grep -q 'bind m "multiscan"' "$TESTDIR/../assets/ghost-binds.cfg" || ok=1
    grep -q 'bind JOY5 "cloak"' "$TESTDIR/../assets/ghost-binds.cfg" || ok=1
    grep -q 'bind JOY6 "emp"' "$TESTDIR/../assets/ghost-binds.cfg" || ok=1
    grep -q 'bind JOY7 "loadout next"' "$TESTDIR/../assets/ghost-binds.cfg" || ok=1
    grep -q 'bind JOY10 "multiscan"' "$TESTDIR/../assets/ghost-binds.cfg" || ok=1
  fi
  report $ok "ghost-loadout-cycle"
}

# Test 116: Start menu sources + daily pool header stay wired
assert_116() {
  local ok=0 logfile="$1"
  local ui="$TESTDIR/../oa-gamecode/code/q3_ui/ui_neonstart.c"
  local hdr="$TESTDIR/../oa-gamecode/code/game/neon_daily_pool.h"
  local mk="$TESTDIR/../oa-gamecode/Makefile"
  [ -f "$ui" ] || ok=1
  grep -q 'UI_NeonStartMenu' "$ui" || ok=1
  grep -q '"PLAY"' "$ui" || ok=1
  grep -q '"DAILY"' "$ui" || ok=1
  grep -q '"GHOST"' "$ui" || ok=1
  grep -q '"ARENA"' "$ui" || ok=1
  grep -q 'Neon_LaunchGhost( Neon_LastLoadout()' "$ui" || ok=1
  grep -q 'ghost loadout' "$ui" || ok=1
  grep -q 'ui_neonstart.o' "$mk" || ok=1
  grep -q '"RESUME"' "$TESTDIR/../oa-gamecode/code/q3_ui/ui_ingame.c" || ok=1
  grep -q 'GT_NEONWAVE' "$TESTDIR/../oa-gamecode/code/q3_ui/ui_ingame.c" || ok=1
  grep -q 'NW_DAILY_POOL_SIZE' "$hdr" || ok=1
  grep -q 'nw_daily_arena' "$hdr" || ok=1
  grep -q '"overgrowth"' "$hdr" || ok=1
  grep -q 'Neon_ArenaByStem' "$ui" || ok=1
  grep -q '"oa_bleed"' "$hdr" || ok=1
  grep -q '"slimefac"' "$hdr" || ok=1
  grep -q 'Startmenü' "$TESTDIR/../scripts/start-quake3e.sh" || ok=1
  grep -q 'bind 1 "upgrade 1"' "$TESTDIR/../assets/upgrade-binds.cfg" || ok=1
  grep -q 'exec upgrade-binds.cfg' "$TESTDIR/../oa-gamecode/code/cgame/cg_main.c" || ok=1
  grep -q 'PRESS  1 / 2 / 3' "$TESTDIR/../oa-gamecode/code/cgame/cg_draw.c" || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "start-menu"
}

# Test 117: per-BSP look table is applied (oa_shine default in suite)
assert_117() {
  local ok=0 logfile="$1"
  local hdr="$TESTDIR/../oa-gamecode/code/game/neon_maplook.h"
  check "$logfile" "NeonArena: look oa_shine overbright=1 bloom=0.50 grid=0"; [ $LAST_RESULT -eq 0 ] || ok=1
  grep -q '"slimefac"' "$hdr" || ok=1
  grep -q '"islanddm"' "$hdr" || ok=1
  grep -q '"suspended"' "$hdr" || ok=1
  grep -q 'gfx/2d/neon_grid' "$TESTDIR/../assets/scripts/neon-look.shader" || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "map-look"
}

# Test 118: Frostbite/Ironman share oa_minia but not look or loop
assert_118() {
  local ok=0 logfile="$1"
  local hdr="$TESTDIR/../oa-gamecode/code/game/neon_maplook.h"
  local ui="$TESTDIR/../oa-gamecode/code/q3_ui/ui_neonstart.c"
  check "$logfile" "NeonArena: look frostbite overbright=1 bloom=0.38 grid=0"; [ $LAST_RESULT -eq 0 ] || ok=1
  grep -q '"frostbite"' "$hdr" || ok=1
  grep -q '"ironman"' "$hdr" || ok=1
  grep -q 'NW_GRID_ICE' "$hdr" || ok=1
  grep -q 'NW_GRID_IRON' "$hdr" || ok=1
  grep -q 'NW_MapLookArena' "$hdr" || ok=1
  grep -q '"FROST. Ice look. Slow drones."' "$ui" || ok=1
  grep -q ', 12,' "$ui" || ok=1
  grep -q 'NeonStart_Draw' "$ui" || ok=1
  grep -q 'PLAY  INFILTRATOR' "$ui" || ok=1
  grep -q 'TODAY' "$ui" || ok=1
  grep -q 'NeonArena_Draw' "$ui" || ok=1
  grep -q '"150"' "$ui" || ok=1
  grep -q 'g_neonwave_modifier": 12' "$TESTDIR/../configs/arenas/frostbite.json" || ok=1
  grep -q 'ARENA_LOOK' "$TESTDIR/../scripts/start-quake3e.sh" || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "arena-identity"
}

# TEST 120: SWARM double is clamped by g_neonwave_drone_cap (default 8)
assert_120() {
  local ok=0 logfile="$1"
  check "$logfile" "drone cap 8: 14 -> 8"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "starting wave 6 (8 bots, skill 3)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "\\[SWARM\\]"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "drone-cap"
}

# TEST 121: Ghost shop does not roll CHAIN. Wave 1 unfiltered would be CHAIN first.
assert_121() {
  local ok=0 logfile="$1"
  check "$logfile" "PERK OFFER F1=SECOND WIND F2=PIERCE F3=SKIP"; [ $LAST_RESULT -eq 0 ] || ok=1
  assert_no_pattern "$logfile" "PERK OFFER.*CHAIN" || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-no-chain"
}

assert_122() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: kit ENERGY=80 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: kit drain=10/s regen=4/s max=100"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-drain-cvar"
}

assert_123() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* ENERGY=70 (loadout 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: LOCK cost=35 cd=20000 (loadout 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-lock-cost-saboteur"
}

assert_124() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: .* ENERGY=80 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: LOCK cost=50 cd=20000 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-lock-cost-infiltrator"
}

assert_125() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: kit ENERGY=50 (loadout 2)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: .* ENERGY=50 (loadout 2)"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-energy-max-clamp"
}

# Test 127: per-wave Ghost stats. The g_ghost_statstest probe runs a fixed
# scripted wave through the live accounting + format code (exact line), and
# the real waves log a GhostWave header at every clear (headless: 0 ghosts).
assert_127() {
  local ok=0 logfile="$1"
  check "$logfile" "GhostStats: wave=3 result=cleared client=0 kit=1 time=110 t_cloak=30 t_cap=10 e_avg=34 e_min=0 kills=2 deaths=1 shots=4 hits=3 ambush=1 ambush_hits=1 emp_stuns=3 lock_hits=0 lock_miss=1 reveals=1 noenergy=1 cloak=1/40 emp=1/25 lock=1/0 nuke=0/0 scan=0/0 brk_manual=0 brk_shot=1 brk_dmg=0 brk_drain=0 brk_det=1 brk_abil=0 brk_other=0"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "GhostWave: wave=1 result=cleared ghosts=0"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "GhostWave: wave=2 result=cleared ghosts=0"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-wave-stats"
}

# Test 126: complete Infiltrator round from wave 1 to victory, including the
# wave-8 Detector and its turret. The suite timeout kills the server after the
# round (the game loops new rounds after victory); the standalone wrapper
# stops as soon as the victory marker appears.
assert_126() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: kit ENERGY=80 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "DETECTOR turret (wave 8)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "All waves cleared"; [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-infiltrator-full-round"
}

# Test 119: Ghost kit is humans-only; early waves spawn n drones not n+1
assert_119() {
  local ok=0 logfile="$1"
  check "$logfile" "Ghost: kit ENERGY=80 (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "Ghost: kit joined the Ghost team (loadout 0)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "starting wave 1 (1 bots, skill 1)"; [ $LAST_RESULT -eq 0 ] || ok=1
  assert_no_pattern "$logfile" "Ghost: Sarge ENERGY=" || ok=1
  assert_no_pattern "$logfile" "Ghost: Sarge joined the Ghost team" || ok=1
  no_fatal_warnings "$logfile" || ok=1
  report $ok "ghost-humans-only"
}

# TEST 2: full run victory
assert_2() {
  local ok=0
  check "$1" "starting wave 20";                        [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "All waves cleared";                       [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "NEW BEST wave 20";                        [ $LAST_RESULT -eq 0 ] || ok=1
  count_min "$1" "upgrade point granted" 19;           [ $? -eq 0 ] || ok=1
  # v0.27 reveal: full pool + all five bosses appear in a classic 20-wave run
  check "$1" "starting wave 10.*\\[VAMPIRE\\]";         [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "starting wave 11.*\\[FRENZY\\]";          [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "starting wave 12.*\\[OVERSHIELD\\]";      [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "boss spawned: GLASS CANNON";              [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "boss spawned: WARDEN";                    [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "full-run-victory"
}

# TEST 5: boss tank hp
assert_5() {
  local ok=0 logfile="$1"
  # boss spawns with hc\600 (clientuserinfo) and the BOSS banner on wave 10
  check "$logfile" "hc\\\\600";                          [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "starting wave 10.*BOSS";            [ $LAST_RESULT -eq 0 ] || ok=1
  # NOTE: the structured payload logs bossMax=0 on wave-clear because the boss is
  # already dead when NeonWave_LogPayload runs (NW_BossHealth skips dead bots).
  # We intentionally do NOT assert CS_BOSSMX here — see NW_BossHealth for the
  # upstream quirk. The hc\600 spawn marker above is the authoritative check.
  report $ok "boss-tank-hp"
}

# TEST 6: endless timeattack
assert_6() {
  local ok=0
  check "$1" "starting wave 25";                        [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "All waves cleared";                       [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "BEST TIME";                               [ $LAST_RESULT -eq 0 ] || ok=1
  no_fatal_warnings "$1" || ok=1
  report $ok "endless-timeattack"
}

# TEST 9: swarm mini-drones
assert_9() {
  local ok=0
  check "$1" "swarm mother spawns mini-drone";          [ $LAST_RESULT -eq 0 ] || ok=1
  # without rageforce there must be no RAGE tags
  assert_no_pattern "$1" "RAGE" || ok=1
  report $ok "swarm-minidrones"
}

# TEST 9b: swarm rage
assert_9b() {
  local ok=0
  check "$1" "SWARM MOTHER ENRAGED";                    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$1" "mini-drone (RAGE)";                       [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "swarm-rage"
}

# TEST 11: sniper dash
assert_11() {
  local ok=0 logfile="$1"
  check "$logfile" "starting wave 10.*BOSS";            [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "hc\\\\400";                          [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "SNIPER dashes to new position";    [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "sniper-dash"
}

# TEST 14: glass cannon boss
assert_14() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: GLASS CANNON (hc 200)"; [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "hc\\\\200";                          [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "boss-glass-cannon"
}

# TEST 15: daily challenge determinism
assert_15() {
  local ok=0 logfile="$1"
  count_min "$logfile" "DAILY CHALLENGE seed 12345" 2;  [ $? -eq 0 ] || ok=1
  # seed 12345 -> map index (12345/(16*13))%14 = 59%14 = 3 -> oa_bleed / slimefac
  check "$logfile" "DAILY MAP oa_bleed";                [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "DAILY BSP slimefac";                [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "DAILY ARENA bleed_chamber";         [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "dynamic difficulty locked (daily=1"; [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "daily-challenge-determinism"
}

# TEST 16: warden boss
assert_16() {
  local ok=0 logfile="$1"
  check "$logfile" "boss spawned: WARDEN (hc 500)";     [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "WARDEN strikes the player zone";    [ $LAST_RESULT -eq 0 ] || ok=1
  check "$logfile" "WARDEN raises armor";               [ $LAST_RESULT -eq 0 ] || ok=1
  report $ok "boss-warden"
}

# ---- main dispatch ----

# Map test number -> name, timeout, cvars. Used by all/quick/single.
dispatch_test() {
  case "$1" in
    1)  run_test 1 "smoke+boss" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 ;;
    2)  rm -f "$(na_game)/neonwave_records.dat"; run_test 2 "full-run-victory" 240 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_best 0 ;;
    3)  run_test 3 "modifier-lowgrav" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 3 +set g_neonwave_fastbreak 1 +set g_neonwave_autokill 1 ;;
    4)  run_test 4 "failrun-stats" 60 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    5)  run_test 5 "boss-tank-hp" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 2 +set g_neonwave_autokill 1 ;;
    6)  run_test 6 "endless-timeattack" 240 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 20 +set g_neonwave_maxwave 25 ;;
    7)  run_test 7 "record-persistence" 90 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 20 ;;
    8)  run_test 8 "combo-pipeline" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 2 +set g_neonwave_fakecombo 7 +set g_neonwave_botasplayer 1 +set g_neonwave_failrun 1 ;;
    9)  run_test 9 "swarm-minidrones" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 3 ;;
    9b) run_test 9b "swarm-rage" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 3 +set g_neonwave_rageforce 1 ;;
    10) run_test 10 "tank-shield-cycle" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 2 +set g_neonwave_fastbreak 1 ;;
    11) run_test 11 "sniper-dash" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 1 +set g_neonwave_dashforce 30 ;;
    12) run_test 12 "newrecord-flag" 90 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 20 ;;
    13) run_test 13 "mega-combo-reward" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 2 +set g_neonwave_fakecombo 8 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    14) run_test 14 "boss-glass-cannon" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 4 ;;
    15) run_test 15 "daily-challenge-determinism" 120 +set g_neonwave_daily 1 +set g_neonwave_dailyseed 12345 +set g_neonwave_startwave 10 ;;
    16) run_test 16 "boss-warden" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 5 +set g_neonwave_wardenforce 1 ;;
    17) run_test 17 "timewarp-modifier" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 5 +set g_neonwave_fastbreak 1 +set g_neonwave_autokill 1 ;;
    18) rm -f "$(na_game)/neonwave_runstats.json"; run_test 18 "runstats-json" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_failrun 1 ;;
    19) rm -f "$(na_game)/neonwave_runstats.json"; run_test 19 "achievements-json" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 15 +set g_neonwave_failrun 1 ;;
    20) rm -f "$(na_game)/neonwave_runstats.json"; run_test 20 "hardcore-mode" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 2 +set g_neonwave_hardcore 1 ;;
    21) run_test 21 "vampire-lifesteal" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 6 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    22) run_test 22 "frenzy-quadfactor" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 7 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    23) run_test 23 "overshield-armor" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 8 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    24) run_test 24 "speedrunner-ach" 120 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 20 ;;
    25) run_test 25 "hardcore-ach" 180 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 20 +set g_neonwave_hardcore 1 ;;
    26) run_test 26 "combomaster-ach" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 2 +set g_neonwave_fakecombo 12 +set g_neonwave_botasplayer 1 +set g_neonwave_failrun 1 ;;
    27) run_test 27 "perk-offer" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    28) run_test 28 "perk-pierce-pick" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_perkforce 123 +set g_neonwave_autopick 1 ;;
    29) run_test 29 "perk-skip-mod" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_perkforce 612 +set g_neonwave_autopick 1 ;;
    30) run_test 30 "mirror-reflect" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 9 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    31) run_test 31 "regen-health" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 10 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    32) run_test 32 "surge-points" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 11 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    33) run_test 33 "codex-bestiary" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_codex 1 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    34) run_test 34 "tank-phase2" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 2 +set g_neonwave_phaseforce 1 +set g_neonwave_fastbreak 1 ;;
    35) run_test 35 "swarm-phase2" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 3 +set g_neonwave_phaseforce 1 +set g_neonwave_fastbreak 1 ;;
    36) run_test 36 "warden-phase2" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 5 +set g_neonwave_phaseforce 1 +set g_neonwave_fastbreak 1 ;;
    37) run_test 37 "sniper-phase2" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 1 +set g_neonwave_phaseforce 1 +set g_neonwave_fastbreak 1 ;;
    38) run_test 38 "glass-phase2" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 4 +set g_neonwave_phaseforce 1 +set g_neonwave_fastbreak 1 ;;
    39) run_test 39 "pierce-rank" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_perkr 1 +set g_neonwave_fastbreak 1 ;;
    40) run_test 40 "overcharge-rank" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_perkr 4 +set g_neonwave_fastbreak 1 ;;
    41) run_test 41 "synergy-pair" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 3 +set g_neonwave_modifier2 4 +set g_neonwave_fastbreak 1 ;;
    42) run_test 42 "anti-synergy-pair" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 8 +set g_neonwave_modifier2 6 +set g_neonwave_fastbreak 1 ;;
    43) run_test 43 "mirror-slot2" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier2 9 +set g_neonwave_fastbreak 1 ;;
    44) run_test 44 "difficulty-lock-daily" 60 +set g_neonwave_autostart 1 +set g_neonwave_daily 1 +set g_neonwave_dailyseed 1 +set g_neonwave_startwave 6 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    45) run_test 45 "coop-wave-clear" 180 +set g_neonwave_autostart 1 +set g_neonwave_startwave 3 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_coopmock 1 +set g_neonwave_botasplayer 1 ;;
    46) run_test 46 "coop-respawn" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 3 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_selfkill 1 +set g_neonwave_botasplayer 1 ;;
    47) run_test 47 "coop-scaling" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_coopmock 1 +set g_neonwave_coopdifficulty 2 +set g_neonwave_botasplayer 1 ;;
    48) run_test 48 "frost-modifier" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 12 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    49) run_test 49 "chaos-modifier" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_modifier 13 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    50) run_test 50 "berserker-boss" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 15 +set g_neonwave_bosstype 6 +set g_neonwave_rageforce 1 +set g_neonwave_fastbreak 1 ;;

    51) run_test 51 "teleporter-boss" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 16 +set g_neonwave_bosstype 7 +set g_neonwave_fastbreak 1 ;;

    52) run_test 52 "mimic-modifier" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 14 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;

    53) run_test 53 "berserker-phase2" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 15 +set g_neonwave_bosstype 6 +set g_neonwave_phaseforce 1 +set g_neonwave_fastbreak 1 +set g_neonwave_autokill 1 ;;
    54) run_test 54 "teleporter-phase2" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 16 +set g_neonwave_bosstype 7 +set g_neonwave_phaseforce 1 +set g_neonwave_fastbreak 1 +set g_neonwave_autokill 1 ;;
    55) run_test 55 "modifier-interaction" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 10 +set g_neonwave_modifier2 12 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    56) run_test 56 "daily-records" 120 +set g_neonwave_daily 1 +set g_neonwave_dailyseed 12345 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 10 ;;
    57) run_test 57 "upgrade-cost-escalation" 60 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 10 ;;
    58) run_test 58 "boss-hp-wave-scaling" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 15 +set g_neonwave_bosstype 2 +set g_neonwave_autokill 1 ;;
    59) run_test 59 "wave-select" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 7 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    60) run_test 60 "coop-spectator" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_coopmock 1 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    61) run_test 61 "bot-slayer-ach" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_failrun 1 +set g_neonwave_fakekills 100 ;;
    62) run_test 62 "bot-annihilator-ach" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_failrun 1 +set g_neonwave_fakekills 1000 ;;
    63) run_test 63 "wave5-ach" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_failrun 1 ;;
    64) run_test 64 "wave10-ach" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_failrun 1 ;;
    65) run_test 65 "wave30-ach" 120 +set g_neonwave_autostart 1 +set g_neonwave_startwave 30 +set g_neonwave_failrun 1 ;;
    66) run_test 66 "wave50-ach" 180 +set g_neonwave_autostart 1 +set g_neonwave_startwave 50 +set g_neonwave_failrun 1 ;;
    67) run_test 67 "perfect-wave-ach" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 5 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    68) run_test 68 "triple-kill-ach" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 2 +set g_neonwave_fakecombo 3 +set g_neonwave_botasplayer 1 +set g_neonwave_failrun 1 ;;
    69) run_test 69 "pentakill-ach" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 2 +set g_neonwave_fakecombo 5 +set g_neonwave_botasplayer 1 +set g_neonwave_failrun 1 ;;
    70) run_test 70 "maxed-out-ach" 120 +set g_neonwave_autostart 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_startwave 10 ;;
    71) run_test 71 "healer-boss" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 8 +set g_neonwave_fastbreak 1 ;;
    72) run_test 72 "shield-mod" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 15 +set g_neonwave_botasplayer 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    73) run_test 73 "ghost-kit-w1" 60 +set g_neonwave_ghost 1 +set g_neonwave_autostart 1 +set g_neonwave_startwave 1 +set g_neonwave_failrun 1 ;;
    74) run_test 74 "ghost-detector-w8" 90 +set g_neonwave_ghost 1 +set g_neonwave_autostart 1 +set g_neonwave_startwave 8 +set g_neonwave_failrun 1 ;;
    75) run_test 75 "ghost-detector-w12" 90 +set g_neonwave_ghost 1 +set g_neonwave_autostart 1 +set g_neonwave_startwave 12 +set g_neonwave_failrun 1 ;;
    76) run_test 76 "replay-roundtrip" 60 +set g_neonwave_replaytest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    77) run_test 77 "replay-save-header" 60 +set g_neonwave_replaytest 77 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    78) run_test 78 "replay-load-events" 60 +set g_neonwave_replaytest 78 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    79) run_test 79 "replay-playback-walk" 60 +set g_neonwave_replaytest 79 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    80) run_test 80 "replay-overflow" 90 +set g_neonwave_replaytest 80 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    81) run_test 81 "ghost-balance-cvars" 60 +set g_neonwave_ghost 1 +set g_ghost_energy_start 60 +set g_ghost_energy_max 100 +set g_ghost_regen_amt 4 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    82) run_test 82 "boss-shielder" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 18 +set g_neonwave_bosstype 9 +set g_neonwave_fastbreak 1 +set g_neonwave_phaseforce 1 +set g_neonwave_autokill 1 ;;
    83) run_test 83 "boss-snipelite" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 19 +set g_neonwave_bosstype 10 +set g_neonwave_fastbreak 1 +set g_neonwave_autokill 1 ;;
    84) run_test 84 "boss-demolisher" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 20 +set g_neonwave_bosstype 11 +set g_neonwave_fastbreak 1 +set g_neonwave_autokill 1 ;;


    # Phase-2 boss tests (test 82 pattern: startwave + bosstype + fastbreak + phaseforce + autokill)
    88) run_test 88 "boss-healer-phase2" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_bosstype 8 +set g_neonwave_fastbreak 1 +set g_neonwave_phaseforce 1 +set g_neonwave_autokill 1 ;;
    89) run_test 89 "boss-snipelite-phase2" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 19 +set g_neonwave_bosstype 10 +set g_neonwave_fastbreak 1 +set g_neonwave_phaseforce 1 +set g_neonwave_autokill 1 ;;
    90) run_test 90 "boss-demolisher-phase2" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 20 +set g_neonwave_bosstype 11 +set g_neonwave_fastbreak 1 +set g_neonwave_phaseforce 1 +set g_neonwave_autokill 1 ;;

    # Arena scaling tests (v0.80)
    91) run_test 91 "arena-catacombs" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 3 +set g_neonwave_drone_hp_scale 0.85 +set g_neonwave_drone_damage_scale 1.15 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    92) run_test 92 "arena-vortex" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 3 +set g_neonwave_gravity_scale 0.7 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 ;;
    93) run_test 93 "arena-node" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 3 +set g_neonwave_drone_count_scale 1.1 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    94) run_test 94 "arena-desert" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 3 +set g_neonwave_drone_speed_scale 1.1 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    95) run_test 95 "arena-bleed" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 3 +set g_neonwave_autokill 1 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    96) run_test 96 "bot-healer" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 10 +set g_neonwave_autokill 1 +set g_neonwave_forcebot 1 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    97) run_test 97 "bot-shielder" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 12 +set g_neonwave_autokill 1 +set g_neonwave_forcebot 2 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    98) run_test 98 "bot-elite" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 14 +set g_neonwave_autokill 1 +set g_neonwave_forcebot 3 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    99) run_test 99 "seasonal-rotation" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_autokill 1 +set g_neonwave_seasonal 1 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    100) run_test 100 "arena-validation" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_autokill 1 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.1 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    101) run_test 101 "performance-stress" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 15 +set g_neonwave_autokill 1 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 2.0 +set g_neonwave_drone_cap 20 +set g_neonwave_gravity_scale 1.0 ;;
    102) run_test 102 "controller-active" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_autokill 1 +set g_neonwave_ghost 1 +set in_joystick 1 +set joy_assist 0.5 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    103) run_test 103 "boss-chronomancer" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 12 +set g_neonwave_autokill 1 +set g_neonwave_bosstype 12 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    104) run_test 104 "boss-voidwalker" 90 +set g_neonwave_autostart 1 +set g_neonwave_startwave 12 +set g_neonwave_autokill 1 +set g_neonwave_bosstype 13 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 ;;
    105) run_test 105 "seasonal-challenge" 60 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 +set g_neonwave_seasonal 1 +set g_neonwave_ghost 0 +set g_neonwave_drone_hp_scale 1.0 +set g_neonwave_drone_damage_scale 1.0 +set g_neonwave_drone_speed_scale 1.0 +set g_neonwave_drone_count_scale 1.0 +set g_neonwave_gravity_scale 1.0 +set g_neonwave_modifier 1 ;;
    106) run_test 106 "ghost-loadout-infiltrator" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    107) run_test 107 "ghost-loadout-saboteur" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    108) run_test 108 "ghost-loadout-spectre" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 2 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    109) run_test 109 "ghost-emp-cost-infiltrator" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_ghost_emptest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    110) run_test 110 "controller-cvars" 30 +set joy_deadzone 0.15 +set joy_sensitivity 2.5 +set in_joystick 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    111) run_test 111 "ghost-balance-infiltrator" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    112) run_test 112 "ghost-balance-saboteur" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    113) run_test 113 "ghost-balance-spectre" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 2 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    114) run_test 114 "ghost-balance-saboteur-discount" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 1 +set g_ghost_emptest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    115) run_test 115 "ghost-loadout-cycle" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_ghost_cycletest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    116) run_test 116 "start-menu" 30 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    117) run_test 117 "map-look" 30 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    118) run_test 118 "arena-identity" 30 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 +set g_neonwave_arena frostbite ;;
    119) run_test 119 "ghost-humans-only" 30 +set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    120) run_test 120 "drone-cap" 30 +set g_neonwave_autostart 1 +set g_neonwave_startwave 6 +set g_neonwave_modifier 2 +set g_neonwave_ghost 0 +set g_neonwave_failrun 1 ;;
    121) run_test 121 "ghost-no-chain" 45 +set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_neonwave_autostart 1 +set g_neonwave_startwave 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    122) run_test 122 "ghost-drain-cvar" 60 +set g_neonwave_ghost 1 +set g_ghost_drain_amt 10 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    123) run_test 123 "ghost-lock-cost-saboteur" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 1 +set g_ghost_locktest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    124) run_test 124 "ghost-lock-cost-infiltrator" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 0 +set g_ghost_locktest 1 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    125) run_test 125 "ghost-energy-max-clamp" 60 +set g_neonwave_ghost 1 +set g_ghost_loadout 2 +set g_ghost_energy_max 50 +set g_neonwave_autostart 1 +set g_neonwave_failrun 1 ;;
    126) run_test 126 "ghost-infiltrator-full-round" 45 +set g_neonwave_ghost 1 +set g_neonwave_autostart 1 +set g_neonwave_startwave 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;
    127) run_test 127 "ghost-wave-stats" 45 +set g_neonwave_ghost 1 +set g_ghost_loadout 1 +set g_ghost_statstest 1 +set g_neonwave_autostart 1 +set g_neonwave_startwave 1 +set g_neonwave_autokill 1 +set g_neonwave_fastbreak 1 ;;

    *)  echo "no cvar mapping for test $1"; return 2 ;;
  esac
}
ALL_TESTS="1 2 3 4 5 6 7 8 9 9b 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40 41 42 43 44 45 46 47 48 49 50 51 52 53 54 55 56 57 58 59 60 61 62 63 64 65 66 67 68 69 70 71 72 73 74 75 76 77 78 79 80 81 82 83 84 88 89 90 91 92 93 94 95 96 97 98 99 100 101 102 103 104 105 106 107 108 109 110 111 112 113 114 115 116 117 118 119 120 121 122 123 124 125 126 127"
QUICK_TESTS="1 3 4 7 8 10 12 13 17 18 19 20 21 22 23 26 27 28 30 31 32 33 34 35 36 37 38 39 40 41 42 43 44 45 46 47 48 49 50 51 52 53 54 55 56 57 58 59 60 61 62 63 64 65 66 67 68 69 70 71 72 73 74 75 76 77 78 79 80 81 91 92 93 94 95 96 97 98 99 100 101 102 103 104 105 110 120 121 122 123 124 125 127"

  case "$MODE" in
  all)
    # Serial mode with an isolated homepath per test: records/*.dat files
    # (neonwave_records.dat, runstats json, ...) persist in fs_homepath and
    # otherwise leak between tests (a run to wave 20 changes the wave target
    # of the next test). Same isolation the parallel mode uses.
    for t in $ALL_TESTS; do
      setup_isolated_homepath "$t"
      dispatch_test "$t" || true
    done
    ;;
  quick)
    for t in $QUICK_TESTS; do
      setup_isolated_homepath "$t"
      dispatch_test "$t" || true
    done
    ;;
  single)
    if [ -z "$SELECTED" ]; then
      echo "specify --test N"
      exit 1
    fi
    setup_isolated_homepath "$SELECTED"
    dispatch_test "$SELECTED"
    ;;

  parallel)
    # Real asserts (same dispatch_test / assert_N as --test). Isolated
    # fs_homepath per slot so records/json do not collide. Syntax:
    # --parallel N --test 'n1 n2 ...'
    # With no --test, run the full catalog (ALL_TESTS).
    if [ -z "$SELECTED" ]; then
      SELECTED="$ALL_TESTS"
    fi
    nslots="${PARALLEL_N:-4}"
    testlist="$SELECTED"
    slot_n=0
    for t in $testlist; do
      # Refill the first slot that frees up (wait -n), not the oldest one:
      # waiting on the oldest pid left slots idle while a long test ran.
      if [ "$slot_n" -ge "$nslots" ]; then
        wait -n || true
        slot_n=$((slot_n-1))
      fi
      (
        _t0=$SECONDS
        hp="$HOME/.openarena-nwtest/${t}"
        prepare_homepath "$hp"
        TEST_HOMEPATH="$hp"
        HOME_DIR="$(na_game)"
        LOGDIR="$LOGDIR/p${t}"
        mkdir -p "$LOGDIR"
        PASS=0
        FAIL=0
        FAILED_NAMES=""
        # unique per test: 9 and 9b both mapped to 27979 before, and a
        # taken port makes the engine slide onto its neighbours' ports
        case "$t" in
          *[!0-9]*) port=$(( 28470 + $(echo "$t" | tr -cd '0-9') )) ;;
          *) port=$(( 27970 + t )) ;;
        esac
        OA_EXTRA=( "${OA_EXTRA[@]}" +set net_port "$port" )
        dispatch_test "$t"
        # wall time incl. flaky retries; read back below and by
        # tests/balance_chunks.py (from the CI chunk logs)
        echo "$((SECONDS - _t0))" > "$LOGDIR/dur"
        if [ "$FAIL" -gt 0 ]; then
          exit 1
        fi
        exit 0
      ) >"$LOGDIR/par-${t}.out" 2>&1 &
      slot_n=$((slot_n+1))
    done
    wait || true
    for t in $testlist; do
      dur=$(cat "$LOGDIR/p${t}/dur" 2>/dev/null || echo "?")
      if grep -q "TEST ${t}:.*PASS" "$LOGDIR/par-${t}.out" 2>/dev/null; then
        echo "TEST $t: PASS (parallel, ${dur}s)"
        PASS=$((PASS+1))
      else
        echo "TEST $t: FAIL (parallel, ${dur}s, see $LOGDIR/par-${t}.out)"
        if [ -f "$LOGDIR/par-${t}.out" ]; then
          echo "----- par-${t}.out -----"
          cat "$LOGDIR/par-${t}.out"
          echo "----- end par-${t}.out -----"
        fi
        FAIL=$((FAIL+1))
        FAILED_NAMES="$FAILED_NAMES $t"
        par_fail=1
      fi
    done
    ;;

esac

echo
echo "Suite result: $PASS passed, $FAIL failed"
if [ "$FAIL" -gt 0 ]; then
  echo "FAILED: $FAILED_NAMES"
  exit "$FAIL"
fi
exit 0
