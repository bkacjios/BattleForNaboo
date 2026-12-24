#!/usr/bin/env python3
"""Finds code that works with 32-bit pointers only (README.md).   check.py [build directory] [--write]

MASK   a 64-bit address & a 32-bit mask (x & ~3u): clears the upper half
WRAP   an unsigned 32-bit index or distance that can go below zero (p[n * 2 - 1] with n = 0): 4 GB too far
CUT    an address converted to 32 bits
Exit code 1 for a line that known.txt does not have. --write adds those lines: only after looking at each."""
import concurrent.futures, json, os, shlex, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
KNOWN = os.path.join(HERE, "known.txt")
LONG = ("unsigned long", "long", "unsigned long long", "long long")
CASTS = ("ParenExpr", "ImplicitCastExpr", "CStyleCastExpr")
sys.setrecursionlimit(20000)


def type_of(n):
    t = n.get("type", {})
    return t.get("desugaredQualType", t.get("qualType", ""))


def inner(n):
    return [x for x in n.get("inner", []) if isinstance(x, dict)]


def is_pointer(n):
    return type_of(n).endswith(("*", "]"))


def u32_part(n):
    while n.get("kind") in CASTS and inner(n) and type_of(n) != "unsigned int":
        n = inner(n)[0]
    return n if type_of(n) == "unsigned int" else None


def may_wrap(n):
    kind, op = n.get("kind"), n.get("opcode")
    if kind == "BinaryOperator" and op == "-" or kind == "UnaryOperator" and op in ("-", "~"):
        return True
    if kind in ("CallExpr", "ArraySubscriptExpr", "MemberExpr") or op in ("&", "%", ">>") or kind == "UnaryOperator" and op == "*":
        return False
    return any(may_wrap(x) for x in inner(n))


def from_pointer(n):
    if n.get("kind") in ("CallExpr", "UnaryExprOrTypeTraitExpr"):
        return False
    return n.get("castKind") == "PointerToIntegral" or any(from_pointer(x) for x in inner(n))


def check(entry):
    args = shlex.split(entry["command"])[1:]
    args = [a for a in args[:args.index("-o")] if a != "-c"]
    run = subprocess.run(["clang", "-w", "-fsyntax-only", "-Xclang", "-ast-dump=json", *args, entry["file"]], capture_output=True, text=True)
    if run.returncode:
        return {("ERROR", entry["file"], 0)}
    found, at = set(), {"file": entry["file"], "line": 0}

    def move(loc):
        for l in (loc, loc.get("expansionLoc") or {}):
            at["file"], at["line"] = l.get("file", at["file"]), l.get("line", at["line"])

    def walk(n):
        r = n.get("range") or {}
        move(n.get("loc") or {}); move(r.get("begin") or {})
        here = (at["file"], at["line"])
        move(r.get("end") or {})
        kind, op, sub = n.get("kind"), n.get("opcode"), inner(n)
        if kind in ("BinaryOperator", "CompoundAssignOperator") and len(sub) == 2:
            if op in ("&", "&=") and type_of(n) in LONG:
                for x in sub:
                    while x.get("kind") == "ParenExpr":
                        x = inner(x)[0]
                    if x.get("castKind") == "IntegralCast" and x["kind"] == "ImplicitCastExpr" and type_of(inner(x)[0]) == "unsigned int":
                        found.add(("MASK",) + here)
            if op in ("+", "-", "+=", "-=") and is_pointer(n):
                for x in sub:
                    y = None if is_pointer(x) else u32_part(x)
                    if y and may_wrap(y):
                        found.add(("WRAP",) + here)
        if kind == "ArraySubscriptExpr" and len(sub) == 2:
            y = u32_part(sub[1])
            if y and may_wrap(y):
                found.add(("WRAP",) + here)
        if n.get("castKind") == "IntegralCast" and type_of(n) in ("int", "unsigned int") and sub and type_of(sub[0]) in LONG and from_pointer(sub[0]):
            found.add(("CUT",) + here)
        for x in sub:
            walk(x)

    walk(json.loads(run.stdout))
    return found


def main():
    args = [a for a in sys.argv[1:] if a != "--write"]
    build = args[0] if args else os.path.join(ROOT, "build-linux64")
    source = os.path.join(ROOT, "src") + "/"
    files = [e for e in json.load(open(os.path.join(build, "compile_commands.json"))) if e["file"].startswith(source) and e["file"].endswith(".c")]
    found = set()
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        for r in pool.map(check, files, chunksize=2):
            found |= r
    known = set(open(KNOWN).read().split("\n")) if os.path.exists(KNOWN) else set()
    new = []
    for kind, path, line in sorted(found, key=lambda x: (x[0], x[1], int(x[2]))):
        if not path.startswith(source):
            continue
        text = "" if kind == "ERROR" else open(path, errors="replace").read().split("\n")[int(line) - 1].strip()
        entry = "%s %s: %s" % (kind, path[len(source):], text)      # without the line number, which changes
        if entry not in known:
            new.append((entry, line))
    for entry, line in new:
        print("%s   (line %s)" % (entry, line))
    if "--write" in sys.argv:
        with open(KNOWN, "a") as f:
            f.write("".join(e + "\n" for e in dict.fromkeys(e for e, _ in new)))
    print("%d files, %d places, %d not in known.txt" % (len(files), len(found), len(new)))
    return 1 if new and "--write" not in sys.argv else 0


if __name__ == "__main__":
    sys.exit(main())
