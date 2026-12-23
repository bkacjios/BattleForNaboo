#!/bin/sh
# Checks every function against the original, without starting the game: tests/run.sh [--learn]
#   check_records.py   what a function is handed must be as large as what it fills in or reads
#   compare/           runs each function of the original and ours on the same made-up memory and compares what they do
# --learn finds out anew which parameters the original looks at (compare/reads.txt); needed when prototypes change.
cd "$(dirname "$0")/.." || exit 2
B=build-tests T="build-tests/types.txt build-tests/code.txt" J="${JOBS:-4}" bad=0
[ -e ../work/bin/bfn_game.exe ] || { echo "tests: ../work/bin/bfn_game.exe is missing, nothing to compare with"; exit 2; }
nice python3 tests/check_records.py || bad=1
JOBS=$J nice tests/compare/build.sh || exit 2
if [ "$1" = --learn ]; then
    nice $B/compare $T --learn -j "$J" | sort > $B/reads.txt && mv $B/reads.txt tests/compare/reads.txt || exit 2
fi
nice $B/compare $T tests/compare/reads.txt -s 60 -j "$J" > $B/r.tsv || exit 2
python3 tests/compare/verdict.py $B/r.tsv || bad=1
exit $bad
