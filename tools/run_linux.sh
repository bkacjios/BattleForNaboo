#!/bin/bash
# Runs the native Linux build (build-linux) with the files in ../work/game/data_pc.
#   tools/run_linux.sh [--headless SECONDS] [--shot SEC,SEC...] [--keys SEC:SCANCODE[:HOLD_MS],...] [LEVEL]
# --headless: on a virtual screen of its own, without sound, at low priority, ended after SECONDS. It then uses copies of the
#   settings and saved games, not the player's. Everything it writes is in RE_TEST_DIR, else ../work/linux-test.
# To find memory errors: RE_GUARD=1 (a read or write outside a memory block or in a freed one crashes at once, and the log
#   says whose block it was), RE_JUNK=1 (new memory is filled with C5). RE_SPEED=2-16: game time runs that much faster.
# LEVEL 1-19 starts with that level. RE_VIDEO, RE_RESOLUTION, RE_AA ... : docs/deviations.md.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
GAME=$ROOT/work/game/data_pc
EXE=${RE_EXE:-$(cd "$(dirname "$0")/.." && pwd)/${RE_BUILD:-build-linux}/battle_for_naboo_re}
SECONDS_MAX=
while [ $# -gt 0 ]; do
    case $1 in
    --headless) SECONDS_MAX=$2; shift 2;;
    --shot) export RE_SHOT=$2; shift 2;;
    --keys) export RE_KEYS=$2; shift 2;;
    *) export RE_LEVEL=$1; shift;;
    esac
done
if [ -z "$SECONDS_MAX" ]; then
    export RE_GAME_DIR=$GAME
    exec "$EXE"
fi
OUT=${RE_TEST_DIR:-$ROOT/work/linux-test}
mkdir -p "$OUT"
rm -f "$OUT"/shot.* "$OUT/bfn_hooks.log"
ln -sf "$GAME/data.bin" "$GAME/data.hdr" "$OUT/"
cp -r "$GAME/saves" "$OUT/" 2>/dev/null || true
cp "$GAME/bfn_re.ini" "$OUT/" 2>/dev/null || true
SIZE=${RE_RESOLUTION:-1280x720}
export RE_GAME_DIR=$OUT RE_SHOT_PATH=$OUT/shot RE_CLOCK=1 RE_RESOLUTION=$SIZE SDL_AUDIO_DRIVER=dummy
env -u WAYLAND_DISPLAY -u DISPLAY nice -n 15 timeout -k 3 "$SECONDS_MAX" dbus-run-session -- kwin_wayland --virtual \
    --width "${SIZE%x*}" --height "${SIZE#*x}" --no-lockscreen --socket "bfn-linux-$$" --exit-with-session "$EXE" \
    > "$OUT/output.txt" 2>&1 || true
grep -E 'crash|memory:|linux:' "$OUT/bfn_hooks.log" || echo "no crash, no memory errors"
grep 'stack smashing' "$OUT/output.txt" || true
tail -1 "$OUT/bfn_hooks.log"
