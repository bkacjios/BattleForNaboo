#!/usr/bin/env bash
# Run Battle for Naboo under Wine.
#
#   tools/run_game.sh [--original|--standalone] [--headless] [--timeout SEC] [--shot SEC[,SEC...]] [-- LEVEL]
#
#   (default)      BFN.exe with bfn_re.dll: the decompiled functions replace the original ones
#   --original     the unmodified game
#   --standalone   the standalone EXE of build-exe/ (or of the build folder in RE_BUILD)
#   --headless     on a virtual screen, without sound: nothing appears on the desktop. --timeout and --shot imply it.
#   --timeout SEC  end the game after SEC seconds
#   --shot SEC     screenshots at these times, as work/logs/<run>.<SEC>s.png
#   --record       with --headless: the sound goes to work/logs/<run>.wav
#   --keys KEYS    with --headless: key presses SEC:SCANCODE[:MS],... (src/re/testkeys.c)
#                  RE_PAD=SEC:NAME[:MS],... does the same with a pad that is not there (RE_SDL, src/sdl/testpad.c)
#   LEVEL          1-19: straight into that level, without intro and menus. With --original this runs bfn_re.dll
#                  with every function switched back, because the game itself has no such option.
#
# DESKTOP=1920x1080 sets the size of the Wine desktop, and with --headless of the virtual screen.
# RE_DISABLE=all or RE_DISABLE=name,name runs the original code of those functions (src/re/hook.c).
# Logs in work/logs/<run>.*: .game.log the game's own log, .re.log bfn_re.dll, .wine.log Wine.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="$ROOT/work"; GAME="$WORK/game/data_pc"
MODE=hooked HEADLESS=0 TIMEOUT=0 SHOT= RECORD=0
while [ $# -gt 0 ]; do
    case "$1" in
        --original) MODE=original ;;
        --standalone) MODE=standalone ;;
        --headless) HEADLESS=1 ;;
        --timeout)  TIMEOUT="$2"; HEADLESS=1; shift ;;
        --shot)     SHOT="$2"; HEADLESS=1; shift ;;
        --record)   RECORD=1; HEADLESS=1 ;;
        --keys)     export RE_KEYS="$2"; HEADLESS=1; shift ;;
        --) shift; break ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
    shift
done
[ -f "$WORK/wineprefix/system.reg" ] || { echo "run tools/setup_wine.sh first" >&2; exit 1; }
exec 8>"$WORK/game.lock"; flock 8      # one run at a time: they share the game folder and the prefix

LEVEL="${1:-}"
[ -z "$LEVEL" ] || export RE_LEVEL="$LEVEL"
[ -z "$LEVEL" ] || [ $MODE != original ] || export RE_DISABLE=all
if [ $MODE = standalone ]; then
    EXE=bfn_standalone.exe NAME=BFN
    cp "$ROOT/decomp/${RE_BUILD:-build-exe}/Battle for Naboo RE.exe" "$GAME/$EXE" || exit 1
elif [ $MODE = original ] && [ -z "$LEVEL" ]; then EXE=bfn.exe NAME=BFN; else
    EXE=bfn_re.exe NAME=BFN_RE
    cp "$ROOT/decomp/build/bfn_re.dll" "$GAME/" || exit 1
    [ "$GAME/$EXE" -nt "$ROOT/decomp/tools/patch_exe.py" ] || python3 "$ROOT/decomp/tools/patch_exe.py" "$GAME/bfn.exe" "$GAME/$EXE" || exit 1
fi
mkdir -p "$WORK/logs"
LOG="$WORK/logs/$(date +%Y%m%d-%H%M%S)-$MODE"
rm -f "$GAME/$NAME.LOG" "$GAME/bfn_hooks.log"
export WINEPREFIX="$WORK/wineprefix" WINEDEBUG="${WINEDEBUG:--all}" WINEDLLOVERRIDES="mscoree,mshtml="
export "${NAME}_ENABLE_LOGFILE=1"
cd "$GAME"

play() {     # the game, in its own Wine desktop: it changes the screen mode
    if [ $HEADLESS = 1 ]; then unset WAYLAND_DISPLAY; export ALSA_CONFIG_PATH="$WORK/headless/asound.conf"; AUDIO=alsa; else AUDIO=pulse; fi
    wine reg add 'HKCU\Software\Wine\Drivers' /v Audio /d $AUDIO /f >/dev/null 2>&1
    wine explorer "/desktop=BFN,${DESKTOP:-1024x768}" "C:\\BFN\\data_pc\\$EXE" "$@" >"$LOG.wine.log" 2>&1 &
    local pid=$! t0=$SECONDS t
    for t in ${SHOT//,/ }; do
        while [ $((SECONDS - t0)) -lt "$t" ] && kill -0 $pid 2>/dev/null; do sleep .2; done
        magick import -window 'BFN - Wine Desktop' "$LOG.${t}s.png" 2>>"$LOG.wine.log" && echo "screenshot: $LOG.${t}s.png"
    done
    if [ "$TIMEOUT" -gt 0 ]; then
        while [ $((SECONDS - t0)) -lt "$TIMEOUT" ] && kill -0 $pid 2>/dev/null; do sleep .2; done
        if kill -0 $pid 2>/dev/null; then echo "still running after $((SECONDS - t0)) s: ended"; else echo "ended by itself after $((SECONDS - t0)) s"; fi
        wineserver -k
    fi
    wait $pid
}

if [ $HEADLESS = 1 ]; then
    [ "$TIMEOUT" -gt 0 ] || TIMEOUT=$(( ${SHOT##*,} + 1 ))
    mkdir -p "$WORK/headless/config"
    printf 'pcm.!default { type null }\nctl.!default { type null }\n' > "$WORK/headless/asound.conf"
    [ $RECORD = 0 ] || printf 'pcm.!default { type plug slave.pcm rec }\npcm.nul { type null }\npcm.rec { type file slave.pcm nul file "%s" format wav }\nctl.!default { type null }\n' "$LOG.wav" > "$WORK/headless/asound.conf"
    export -f play; export LOG EXE SHOT TIMEOUT HEADLESS WORK GAME
    SCREEN=${DESKTOP:-1024x768}
    # Its own session bus and settings: it must not talk to the desktop's KWin.
    env -u WAYLAND_DISPLAY -u DISPLAY XDG_CONFIG_HOME="$WORK/headless/config" timeout -k 2 $((TIMEOUT + 15)) dbus-run-session -- \
        kwin_wayland --virtual --width "${SCREEN%x*}" --height "${SCREEN#*x}" --xwayland --no-lockscreen --socket "bfn-$$" \
        --exit-with-session "$ROOT/decomp/tools/headless_play.sh" 2>"$LOG.kwin.log"
else
    play
fi
[ -f "$NAME.LOG" ] && mv "$NAME.LOG" "$LOG.game.log"
[ -f bfn_hooks.log ] && mv bfn_hooks.log "$LOG.re.log"
echo "logs: $LOG.*"
