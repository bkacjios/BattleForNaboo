#!/usr/bin/env bash
# Build the Wine runtime for Battle for Naboo (can be run again).
#   work/wineprefix  its own prefix; C:\BFN = work/game, D: = work/disc (a CD-ROM labelled BFN_PC)
#   work/disc        links to the files of work/cd, plus Wine's volume label file
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="$ROOT/work"
export WINEPREFIX="$WORK/wineprefix" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
[ -d "$WORK/game/data_pc" ] || { echo "run tools/unpack_disc.py first" >&2; exit 1; }
mkdir -p "$WORK/logs" "$WORK/disc"
[ -f "$WINEPREFIX/system.reg" ] || wineboot -i
ln -sfn ../cd/Install "$WORK/disc/Install"
ln -sfn ../cd/BattleforNaboo.exe "$WORK/disc/BattleforNaboo.exe"
printf 'BFN_PC\n' > "$WORK/disc/.windows-label"
ln -sfn ../../game "$WINEPREFIX/drive_c/BFN"
ln -sfn ../../disc "$WINEPREFIX/dosdevices/d:"
wine regedit /S "$(winepath -w "$ROOT/decomp/tools/bfn.reg")"
wineserver -w
echo "runtime ready: $WINEPREFIX"
