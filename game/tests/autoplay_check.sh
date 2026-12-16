#!/usr/bin/env bash
# The automatic player (sim/auto_player.h) plays the real game through 30
# waves with both kits: no crash, and no wave that does not end. Hidden
# (Xvfb), silent, with a data directory of its own; under a minute.
#   tests/autoplay_check.sh [BINARY]       default: build/neon-arena
set -euo pipefail
BIN=$(realpath "${1:-$(dirname "$0")/../build/neon-arena}")
export SDL_VIDEO_DRIVER=x11 SDL_AUDIO_DRIVER=dummy
unset WAYLAND_DISPLAY
NEON_DATA_DIR=$(mktemp -d)
export NEON_DATA_DIR
trap 'rm -r -- "$NEON_DATA_DIR"' EXIT
cd "$(dirname "$0")/.."
play() {
    local out rc=0
    out=$(timeout 300 xvfb-run -a -s "-screen 0 1280x720x24" "$BIN" --autoplay "$@" 2>&1) || rc=$?
    grep -aE '^(AutoRun|AutoStuck|AutoPlayer):' <<<"$out" || true
    if [ "$rc" -ne 0 ]; then
        tail -20 <<<"$out"
        echo "FAILED (exit $rc): --autoplay $*"
        return 1
    fi
}
play 5 --lives 50 --skill 0.35
play 5 --lives 50 --skill 0.35 --style mixed
play 5 --lives 50 --skill 0.6 --ghost
echo "automatic player: all runs finished"
