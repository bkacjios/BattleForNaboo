#!/usr/bin/env bash
# One pass/fail check before a commit: build HEAD plus the working-tree versions of FILES,
# with RE_FIXES off and on, audit the hooks in FILES against the fresh DLL (off), and check the
# partial-register mask selects of the hooked functions.
#
#   tools/check.sh [--tree NAME] [-v] FILES...
#
# FILES: paths relative to the repo or the cwd (src/*.c, headers, annotations...). A file that
# no longer exists in the working tree is deleted from the check tree.
# The check tree is private and persistent: $SCRATCH/<name>/tree (SCRATCH default
# ~/.cache/bfn-check, name default $USER-<hash of cwd>; pass --tree NAME for a second one).
# It holds exactly HEAD plus FILES, never other uncommitted changes. Only files whose content
# changed are rewritten, so Ninja rebuilds incrementally (build-off/, build-on/ next to the tree).
# ccache is used when installed.
#
# Output: build error counts, hook audit mismatches (ret N = error, jcc/call counts = warning),
# mask selects to check, then one line `PASS` or `FAIL: reasons`. Exit 1 on FAIL.
# -v: all compiler errors and all mask lines.
set -u
REPO=$(cd "$(dirname "$0")/.." && pwd -P)
NAME="$USER-$(pwd -P | sha1sum | cut -c1-8)"
VERBOSE=0
FILES=()
while [ $# -gt 0 ]; do
    case "$1" in
        --tree) NAME=$2; shift 2 ;;
        -v) VERBOSE=1; shift ;;
        -h|--help) sed -n '2,19p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) FILES+=("$1"); shift ;;
    esac
done
SCRATCH=${SCRATCH:-${XDG_CACHE_HOME:-$HOME/.cache}/bfn-check}
D=$SCRATCH/$NAME
TREE=$D/tree
mkdir -p "$TREE"
exec 9>"$D/lock"
flock 9                                       # one check per tree at a time

# --- file list, relative to the repo ---
REL=()
for f in "${FILES[@]}"; do
    case "$f" in /*) a=$f ;; *) a=$(pwd -P)/$f ;; esac
    a=$(realpath -m "$a")
    case "$a" in "$REPO"/*) REL+=("${a#"$REPO"/}") ;; *) echo "not in the repo: $f" >&2; exit 2 ;; esac
done

# --- sync the tree: HEAD + FILES; rewrite only what changed (mtimes of the rest stay) ---
cd "$REPO" || exit 2
export LC_ALL=C
git ls-tree -r HEAD | awk -F'\t' '{ split($1, a, " "); if (a[2] == "blob") print $2 "\t" a[3] }' > "$D/want.head" || exit 2
: > "$D/overlay"
for p in "${REL[@]}"; do
    if [ -f "$p" ]; then printf '%s\twt:%s\n' "$p" "$(git hash-object -- "$p")" >> "$D/overlay"
    else printf '%s\tDEL\n' "$p" >> "$D/overlay"; fi
done
awk -F'\t' 'FILENAME == ARGV[1] { ov[$1] = $2; next } !($1 in ov) { print } END { for (p in ov) if (ov[p] != "DEL") print p "\t" ov[p] }' \
    "$D/overlay" "$D/want.head" | sort > "$D/want"
[ -f "$D/syncing" ] || [ ! -f "$D/have" ] && : > "$D/have"      # interrupted sync: start over
touch "$D/syncing"
awk -F'\t' -v out="$D" 'FILENAME == ARGV[1] { have[$1] = $2; next }
    { if (have[$1] != $2) { if ($2 ~ /^wt:/) print $1 > (out "/cp"); else print $1 > (out "/ar") } delete have[$1] }
    END { for (p in have) print p > (out "/rm") }' "$D/have" "$D/want"
touch "$D/cp" "$D/ar" "$D/rm"
NCH=$(cat "$D/cp" "$D/ar" "$D/rm" | wc -l)
while IFS= read -r p; do rm -f "$TREE/$p"; rmdir -p --ignore-fail-on-non-empty "$(dirname "$TREE/$p")" 2>/dev/null; done < "$D/rm"
# the named files are compared every run (cheap), so a stale or edited tree copy is replaced
for p in "${REL[@]}"; do [ -f "$p" ] && ! cmp -s "$p" "$TREE/$p" && ! grep -qxF "$p" "$D/cp" && echo "$p" >> "$D/cp"; done
if [ -s "$D/ar" ]; then
    if [ ! -s "$D/have" ]; then git archive HEAD | tar -x -m -C "$TREE"
    else tr '\n' '\0' < "$D/ar" | xargs -0 git --literal-pathspecs archive HEAD -- | tar -x -m -C "$TREE"; fi \
        || { echo "sync failed" >&2; exit 2; }
fi
while IFS= read -r p; do mkdir -p "$TREE/$(dirname "$p")"; cp -- "$p" "$TREE/$p"; done < "$D/cp"
mv "$D/want" "$D/have"; rm -f "$D/syncing" "$D/cp" "$D/ar" "$D/rm"

# --- build ---
# ccache (when installed) with one shared cache, so all trees share hits
LAUNCHER=(-DCMAKE_C_COMPILER_LAUNCHER=)
if command -v ccache >/dev/null; then
    LAUNCHER=(-DCMAKE_C_COMPILER_LAUNCHER=ccache)
    export CCACHE_DIR=${CCACHE_DIR:-$HOME/.cache/ccache}
    export CCACHE_BASEDIR=$D             # paths inside the tree hash the same in every tree
    export CCACHE_NOHASHDIR=1
fi
build() {       # off: the original's bugs kept, on: RE_FIXES
    local B=$D/build-$1 V=OFF
    [ "$1" = on ] && V=ON
    {
        # configure on first use, or when ccache appeared or went away
        if [ ! -f "$B/build.ninja" ] || ! grep -qx "CMAKE_C_COMPILER_LAUNCHER:[A-Z]*=${LAUNCHER[0]#*=}" "$B/CMakeCache.txt"; then
            cmake -S "$TREE" -B "$B" -G Ninja -DRE_FIXES=$V "${LAUNCHER[@]}" >/dev/null || echo "error: cmake configure failed"
        fi
        cmake --build "$B" --target bfn_re -- -k 0
    } > "$D/build-$1.log" 2>&1
}
T0=$(date +%s.%N)
build off
build on
T1=$(date +%s.%N)
FAIL=()
WARN=()
errs() { grep -E 'error:|undefined reference to|FAILED:' "$D/build-$1.log" | grep -v '^FAILED:' | sed "s|$TREE/||g"; }
for v in off on; do
    n=$(errs $v | grep -c .)
    w=$(grep -c 'warning:' "$D/build-$v.log")
    echo "build RE_FIXES=$v: $n errors, $w warnings in recompiled files"
    if [ "$n" -gt 0 ]; then
        FAIL+=("build $v ($n errors)")
        if [ $VERBOSE = 1 ]; then errs $v; else errs $v | head -4; fi
    fi
done
printf 'synced %d files, built in %.1fs\n' "$NCH" "$(echo "$T1 - $T0" | bc)"

# --- hook audit and mask selects of the given C files ---
CFILES=()
for p in "${REL[@]}"; do case "$p" in *.c) [ -f "$TREE/$p" ] && grep -q 'RE_HOOK' "$TREE/$p" && CFILES+=("$TREE/$p") ;; esac; done
if [ ${#CFILES[@]} -gt 0 ]; then
    if [ -f "$D/build-off/bfn_re.dll" ] && [ "${#FAIL[@]}" = 0 ]; then
        # compact lines: "addr name what orig->new" with only the differing counts
        AUD=$(BFN_DLL="$D/build-off/bfn_re.dll" python3 "$REPO/tools/audit_hooks.py" "${CFILES[@]}" 2>&1 | sed "s|$TREE/||g" |
            awk '/ orig ret=/ { match($0, /orig ret=(\S*) jcc=([0-9]+) call=([0-9]+) \| new ret=(\S*) jcc=([0-9]+) call=([0-9]+)/, m)
                    o = $1 " " $2
                    if ($0 ~ / RET( |$)/) o = o " RET ret " m[1] "->" m[4]
                    if ($0 ~ / JCC( |$)/) o = o " JCC " m[2] "->" m[5]
                    if ($0 ~ / CALL( |$)/) o = o " CALL " m[3] "->" m[6]
                    print o; next } { print }')
        RET=$(echo "$AUD" | grep -vE '^[0-9a-f]{8} \S+( (JCC|CALL) \S+)+$' | grep .)
        CNT=$(echo "$AUD" | grep -E '^[0-9a-f]{8} \S+( (JCC|CALL) \S+)+$')
        nh=$(grep -ho 'RE_HOOK(' "${CFILES[@]}" | wc -l)
        nr=$(echo -n "$RET" | grep -c .); nc=$(echo -n "$CNT" | grep -c .)
        echo "audit: $nh hooks, $nr errors, $nc jcc/call count warnings"
        [ -n "$RET" ] && echo "$RET" | sed 's/^/  ERR  /'
        if [ -n "$CNT" ]; then
            if [ $VERBOSE = 1 ]; then echo "$CNT" | sed 's/^/  warn /'; else echo "$CNT" | head -8 | sed 's/^/  warn /'
                [ "$nc" -gt 8 ] && echo "  ... $((nc - 8)) more (-v)"; fi
        fi
        [ "$nr" -gt 0 ] && FAIL+=("audit ($nr)")
        [ "$nc" -gt 0 ] && WARN+=("$nc jcc/call diffs")
    else
        echo "audit: skipped (build failed)"
    fi
    CALLS=$(python3 "$REPO/tools/audit_calls.py" "${CFILES[@]}" 2>&1)
    echo "$CALLS" | tail -1
    ne=$(echo -n "$CALLS" | grep -c '^  ERR\|Error')
    [ "$ne" -gt 0 ] && { echo "$CALLS" | grep '^  ERR\|Error'; FAIL+=("calls ($ne)"); }
    MSK=$(python3 "$REPO/tools/check_masks.py" --src-root "$TREE" "${CFILES[@]}" 2>&1)
    nok=$(echo -n "$MSK" | grep -c '^ok'); nchk=$(echo -n "$MSK" | grep -c '^CHECK'); nw=$(echo -n "$MSK" | grep -c -v '^ok\|^CHECK')
    echo "masks: $nok ok, $nchk CHECK, $nw wrong"
    if [ $VERBOSE = 1 ]; then echo -n "$MSK" | grep . | sed 's/^/  /'
    else echo -n "$MSK" | grep -v '^ok' | head -8 | sed 's/^/  /'; fi
    [ "$nw" -gt 0 ] && FAIL+=("masks ($nw wrong)")
    [ "$nchk" -gt 0 ] && WARN+=("$nchk masks to check")
fi

if [ ${#FAIL[@]} -gt 0 ]; then
    (IFS=';'; echo "FAIL: ${FAIL[*]}${WARN:+ | warnings: ${WARN[*]}}"); exit 1
fi
(IFS=';'; echo "PASS${WARN:+ (warnings: ${WARN[*]})}")
