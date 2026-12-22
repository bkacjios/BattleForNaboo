#!/bin/bash
# Apply decomp/types + decomp/annotations to the Ghidra project, then re-export the game.
# Serialized with flock: the Ghidra project allows one writer at a time.
# Output: analysis/ghidra/export/game/ (decomp/, functions.tsv, strings.tsv, callgraph.tsv)
# Errors: grep "ANNOTATION ERROR" in the printed log path.
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
G=$R/analysis/ghidra
LOG=$G/logs/apply_$(date +%H%M%S)_$$.txt
exec 9>$G/project.lock
flock 9
# FRESH=1 re-imports and re-analyzes the original binary first, so the project holds exactly the
# current annotations (use after removing or renaming annotations).
if [ "$FRESH" = 1 ]; then
  SRC=(-import "$R/work/bin/bfn_game.exe" -overwrite)
else
  SRC=(-process bfn_game.exe -noanalysis)
fi
/opt/ghidra/support/analyzeHeadless "$G/project" BattleForNaboo "${SRC[@]}" \
  -scriptPath "$R/decomp/tools/ghidra" \
  -postScript CreateJumpTableFunctions.java \
  -postScript ApplyAnnotations.java "$R/decomp" \
  -postScript ExportAll.java "$G/export/game" > "$LOG" 2>&1 || { echo "ghidra failed, see $LOG"; exit 1; }
grep -E "ANNOTATION ERROR|applied [0-9]+ functions|types:|jump table:" "$LOG" | sed 's/^.*> //' | head -50
echo "log: $LOG"
