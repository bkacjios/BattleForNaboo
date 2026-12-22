#!/bin/sh
# Unpacks data.hdr/data.bin into one file per resource, and checks that packing them again gives the same archive.
# usage: extract.sh GAME_DIR OUT_DIR    GAME_DIR is the installed game (with data_pc/)
# The output is copyrighted game data: never publish it.
set -eu
[ $# -eq 2 ] || { sed -n '2,4s/^# //p' "$0" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
hdr=$1/data_pc/data.hdr
[ -f "$hdr" ] || { echo "no $hdr" >&2; exit 1; }
build=$here/../../build-arc
cmake -S "$here/arc" -B "$build" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$build" >/dev/null
mkdir -p "$2"
"$build/bfnarc" extract "$hdr" "$2/data"
tmp=$(mktemp -d "$2/repack.XXXXXX")
trap 'rm -r "$tmp"' EXIT
"$build/bfnarc" pack "$2/data" "$tmp/data.hdr"
cmp "$tmp/data.hdr" "$hdr"
cmp "$tmp/data.bin" "$1/data_pc/data.bin"
echo "repacked archive is identical"
