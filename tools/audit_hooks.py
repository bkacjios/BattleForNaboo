#!/usr/bin/env python3
""" compare each RE_HOOK'd function in the given source files with the original code.
Per function prints: original/compiled `ret N`, conditional-branch count, and call count; flags differences.
Usage: audit_hooks.py src/gsys/*.c [--all]   (needs build/bfn_re.dll and the original EXE)
Environment: BFN_DLL (default build/bfn_re.dll), BFN_ROOT (default: parent of the repo) for work/bin/bfn_game.exe and the Ghidra export."""
import os, re, subprocess, sys
REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
ROOT = os.environ.get('BFN_ROOT', os.path.dirname(REPO))
EXE = ROOT + '/work/bin/bfn_game.exe'
DLL = os.environ.get('BFN_DLL', REPO + '/build/bfn_re.dll')
FT = ROOT + '/analysis/ghidra/export/game/functions.tsv'
def load_sizes(path):
    r = {}
    for l in open(path):
        p = l.split('\t')
        try: r[int(p[0], 16)] = int(p[2])
        except (ValueError, IndexError): pass
    return r
# tools/apply.sh writes the table anew and takes a while: until it is complete, the last complete copy counts.
sizes = load_sizes(FT) if os.path.exists(FT) else {}
KEEP = FT + '.last'
kept = load_sizes(KEEP) if os.path.exists(KEEP) else {}
if len(sizes) >= max(len(kept) - 50, 4000):
    if sizes != kept:
        tmp = '%s.%d' % (KEEP, os.getpid())
        with open(tmp, 'w') as f: f.write(open(FT).read())
        os.replace(tmp, KEEP)
elif kept: sizes = kept
syms = {}; addrs = []
for l in subprocess.check_output(['nm', '-n', DLL]).decode().split('\n'):
    p = l.split()
    if len(p) == 3 and p[1] in 'TtDdBbRr': addrs.append(int(p[0], 16))
    if len(p) == 3 and p[1] in 'Tt': syms.setdefault(p[2], int(p[0], 16))
BARE = {}   # undecorated name -> first matching symbol (C: _f, @f@8, _f@8; C++ manglings)
for s in syms:
    m = re.fullmatch(r'(?:@|_{1,2})(?:Z\d+)?(\w+?)(?:@\d+)?', s) or re.match(r'__Z\d+([A-Za-z_]\w*?)[A-Z]', s)
    if m: BARE.setdefault(m.group(1), s)
def find_sym(fn):
    if fn in BARE: return BARE[fn]
    for s in syms:
        if re.fullmatch(r'(?:@|_{1,2})(Z\d+)?%s(@\d+)?' % re.escape(fn), s) or re.match(r'__Z\d+%s[A-Z]' % re.escape(fn), s): return s
    return None
def stats(lines):
    ret = set(); jcc = 0; call = 0; jmp = 0; global LASTCALLS; LASTCALLS = []
    for t in lines:
        m = re.match(r'\s*[0-9a-f]+:\t(?:[0-9a-f]{2} )+\s*\t?(\S+)\s*(.*)', t)
        if not m: continue
        op, arg = m.group(1), m.group(2)
        if op.startswith('ret'): ret.add(arg.strip())
        elif op.startswith('j') and op != 'jmp': jcc += 1
        elif op == 'jmp': jmp += 1
        elif op == 'call': call += 1; LASTCALLS.append(arg.strip())
    return sorted(ret), jcc, call, jmp
import bisect
DIS = {}
def dis(path, a, b):
    """Lines of `objdump -d` of path (the DLL) in [a, b); the whole file is disassembled once."""
    if path not in DIS:
        lines = subprocess.check_output(['objdump', '-d', '-M', 'intel', path]).decode().split('\n')
        keys, keep = [], []
        for t in lines:
            m = re.match(r'\s*([0-9a-f]+):\t', t)
            if m: keys.append(int(m.group(1), 16)); keep.append(t)
        DIS[path] = (keys, keep)
    keys, keep = DIS[path]
    return keep[bisect.bisect_left(keys, a):bisect.bisect_left(keys, b)]
def unlisted_size(a):
    """A function that is not in the Ghidra export ends at the first ret with padding behind it."""
    out = subprocess.check_output(['objdump', '-d', '-M', 'intel', '--start-address=%#x' % a, '--stop-address=%#x' % (a + 0x3000), EXE]).decode().split('\n')
    ins = [(int(m.group(1), 16), m.group(2)) for m in (re.match(r'\s*([0-9a-f]+):\t(?:[0-9a-f]{2} )+\s*\t?(\S+(?:\s+edi,edi$)?)', t) for t in out) if m]
    for (x, op), (y, nxt) in zip(ins, ins[1:]):
        # mov edi,edi pads the code in front of a switch table
        if op.startswith('ret') and (nxt in ('nop', 'int3') or nxt.endswith('edi,edi') or y % 16 == 0): return y - a
    return 16
def orig(a):
    sz = sizes.get(a, 0) or unlisted_size(a)
    if sz == 1 and stats(subprocess.check_output(['objdump', '-d', '-M', 'intel', '--start-address=%#x' % a, '--stop-address=%#x' % (a + 1), EXE]).decode().split('\n'))[0] == []:
        sz = unlisted_size(a)   # an entry that Ghidra made without disassembling it
    # per function: a linear disassembly of the whole EXE loses sync after data in .text
    out = subprocess.check_output(['objdump', '-d', '-M', 'intel', '--start-address=%#x' % a, '--stop-address=%#x' % (a + sz), EXE]).decode().split('\n')
    st = stats(out)
    if not st[0] and not st[1] and not st[2]:   # stub that jumps over its dead body: the ret is in the epilogue it jumps to
        ins = [m for m in (re.match(r'\s*[0-9a-f]+:\t(?:[0-9a-f]{2} )+\s*\t?jmp\s+(?:0x)?([0-9a-f]+)$', t) for t in out) if m]
        if len(ins) == 1:
            t = int(ins[0].group(1), 16)
            tail = subprocess.check_output(['objdump', '-d', '-M', 'intel', '--start-address=%#x' % t, '--stop-address=%#x' % (t + 8), EXE]).decode().split('\n')
            n = next((i for i, x in enumerate(tail) if re.search(r'\tret', x)), None)
            if n is not None: st = (stats(tail[:n + 1])[0],) + st[1:]
    elif not st[0]:   # Ghidra's size leaves out code after a noreturn call (longjmp): the ret follows just behind, before the next function
        tail = subprocess.check_output(['objdump', '-d', '-M', 'intel', '--start-address=%#x' % a, '--stop-address=%#x' % (a + sz + 16), EXE]).decode().split('\n')
        for x in tail:
            m = re.match(r'\s*([0-9a-f]+):\t(.*)', x)
            if not m: continue
            if int(m.group(1), 16) >= a + sz and re.search(r'push\s+ebp', x): break
            if re.search(r'\tret', x): st = (stats([x])[0],) + st[1:]; break
    return st
addrs.sort()
def comp(sym):
    start = syms[sym]; i = bisect.bisect_right(addrs, start)
    stop = addrs[i] if i < len(addrs) else start + 0x2000   # up to the next symbol
    return stats(dis(DLL, start, stop))
show_all = '--all' in sys.argv
for path in [x for x in sys.argv[1:] if not x.startswith('--')]:
    for m in re.finditer(r'RE_HOOK\((0x[0-9A-Fa-f]+),\s*(\w+)\)', open(path).read()):
        a = int(m.group(1), 16); fn = m.group(2)
        s = find_sym(fn)
        if not s: print('%08x %s: no symbol' % (a, fn)); continue
        o = orig(a); oc = list(LASTCALLS); c = comp(s); cc = list(LASTCALLS)
        flag = []
        if o[0] != c[0] and not (not c[0] and c[3]) and not (not o[0] and o[3]): flag.append('RET')   # no ret + a jmp = tail call (callee pops)
        if o[1] != c[1]: flag.append('JCC')
        if o[2] != c[2]: flag.append('CALL')
        if flag or show_all:
            if '--calls' in sys.argv and 'CALL' in flag: print('   orig calls', oc, '\n   new calls ', cc)
            print('%08x %-40s orig ret=%s jcc=%d call=%d | new ret=%s jcc=%d call=%d  %s' % (a, fn, o[0], o[1], o[2], c[0], c[1], c[2], ' '.join(flag)))
