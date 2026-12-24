#!/usr/bin/env python3
"""Finds blocks of the original data that are too small in 64 bits (README.md).   layout.py [64-bit binary]

A structure with pointers grows in 64 bits, so its variable has to be an RE_VAR with storage of its own (RE_VAR_DEF). A block
that stays in the original data (RE_GLOBAL, RE_ARRAY, RE_ADDR) runs into the variable behind it. The type of the macro does
not show it when it is only bytes or void*: this looks at what the functions that get the block take it for.
Exit code 1 when there is one."""
import json, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
BINARY = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build-linux64", "battle_for_naboo_re")

GDB = r'''
import gdb, json
def grows(t, seen=()):
    t = t.strip_typedefs()
    if t.code in (gdb.TYPE_CODE_PTR,):
        return True
    if t.code == gdb.TYPE_CODE_ARRAY:
        return grows(t.target(), seen)
    if t.code in (gdb.TYPE_CODE_STRUCT, gdb.TYPE_CODE_UNION):
        return any(grows(f.type, seen) for f in t.fields() if hasattr(f, "bitpos"))
    return False
out = {}
for name in json.load(open(NAMES)):
    try:
        t = gdb.parse_and_eval("'%s'" % name).type
    except gdb.error:
        continue
    if t.code != gdb.TYPE_CODE_FUNC:
        continue
    args = []
    for f in t.fields():
        p = f.type.strip_typedefs()
        s = p.target().strip_typedefs() if p.code == gdb.TYPE_CODE_PTR else None
        args.append(str(p.target()) if s is not None and s.code in (gdb.TYPE_CODE_STRUCT, gdb.TYPE_CODE_UNION) and grows(s) else "")
    out[name] = args
json.dump(out, open(RESULT, "w"))
'''


def split_args(s):
    """The arguments of a call; s starts behind its bracket."""
    args, depth, start = [], 0, 0
    for i, c in enumerate(s):
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                return args + [s[start:i]]
            depth -= 1
        elif c == "," and depth == 0:
            args.append(s[start:i])
            start = i + 1
    return args


files = {}
for d, _, names in os.walk(os.path.join(ROOT, "src")):
    for n in names:
        if n.endswith((".c", ".h")):
            p = os.path.join(d, n)
            text = open(p, encoding="utf-8", errors="replace").read()
            files[p] = re.sub(r"//[^\n]*", "", text)

hooks = {}
for text in files.values():
    for addr, name in re.findall(r"RE_HOOK\(\s*0x([0-9A-Fa-f]+)\s*,\s*(\w+)\s*\)", text):
        hooks[int(addr, 16)] = name

with tempfile.TemporaryDirectory() as tmp:
    names, result, script = (os.path.join(tmp, x) for x in ("names", "result", "script.py"))
    json.dump(sorted(set(hooks.values())), open(names, "w"))
    open(script, "w").write("NAMES = %r\nRESULT = %r\n" % (names, result) + GDB)
    subprocess.run(["gdb", "-q", "-nx", "-batch", "-ex", "set debuginfod enabled off", "-x", script, BINARY], check=True, stdout=subprocess.DEVNULL)
    params = json.load(open(result))
if len(params) < 1000:
    sys.exit("only %d functions found in %s: built without debug information?" % (len(params), BINARY))

DATA = r"^[ \t]*#[ \t]*define[ \t]+(\w+)(?:\([^)]*\))?[ \t]+.*?\b(RE_GLOBAL|RE_ARRAY|RE_ADDR)\("
shared = {m[0] for p, t in files.items() if p.endswith(".h") for m in re.findall(DATA, t, re.M)}
bad = set()
for path, text in files.items():
    local = shared | {m[0] for m in re.findall(DATA, text, re.M)}
    funcs = {n: hooks[int(a, 16)] for a, n in re.findall(r"RE_FUNC\(\s*0x([0-9A-Fa-f]+)\s*,[^,]+,[^,]+,\s*(\w+)", text) if int(a, 16) in hooks}
    code = re.sub(r"^[ \t]*#[ \t]*define.*$", lambda m: " " * len(m[0]), text, flags=re.M)
    for m in re.finditer(r"\b(\w+)\s*\(", code):
        types = params.get(funcs.get(m[1], m[1]))
        if not types or not any(types):
            continue
        for arg, t in zip(split_args(code[m.end():m.end() + 2000]), types):
            arg = re.sub(r"^(\s*\([\w\s*]+\*\s*\))+", "", arg.strip()).strip()
            block = re.match(r"\(*&?\s*(\w+)", arg)
            if t and block and (block[1] in local or block[1] == "RE_ADDR") and "->" not in arg:
                bad.add((os.path.relpath(path, ROOT), text.count("\n", 0, m.start()) + 1, m[1], arg, t))
for path, line, func, arg, t in sorted(bad):
    print("%s:%d: %s takes %s for %s" % (path, line, func, arg, t))
print("%d functions, %d blocks of the original data that grow" % (len(params), len(bad)))
sys.exit(bool(bad))
