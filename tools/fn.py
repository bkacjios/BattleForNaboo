#!/usr/bin/env python3
"""Compact view of one original function for porting.

    tools/fn.py ADDR|NAME [--c] [--ghidra] [--raw]

Prints a header (name, address, size, calling convention, ret N, prototype, hook location), then the
disassembly, one instruction per line: offset from the function start, mnemonic, operands.
- Calls and absolute addresses are named from annotations/functions.tsv, globals.tsv, then the
  Ghidra export; imports as DLL!Name. `g+0x10?` means an offset into a global of unknown size.
- Jump targets are labels `Lxxxx` (xxxx = offset). Jump tables (and their byte index tables) are
  printed as a case list: `case values -> label`.
- x87 memory operands show their width: f32/f64/f80 (fld, fadd...), i16/i32/i64 (fild, fistp...).
- Float constants loaded from memory and float-looking immediates show their value; immediates
  pointing at ASCII strings show the string.
- `sbb r,r; and; add` selects show both values; MASK! marks a partial-register `and` (the -1 case is
  NOT imm+k).
--c       also print the C body if the function is hooked in src/ (RE_HOOK).
--ghidra  also print Ghidra's decompile from the export (never runs Ghidra).
--raw     do not collapse runs of identical instructions.
Environment: BFN_ROOT (default: parent of the repo).
"""
import bisect, glob, os, re, struct, subprocess, sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
ROOT = os.environ.get('BFN_ROOT', os.path.dirname(REPO))
EXE = ROOT + '/work/bin/bfn_game.exe'
EXPORT = ROOT + '/analysis/ghidra/export/game/'
FUNCMAP = ROOT + '/analysis/notes/funcmap.tsv'
from partial_masks import mask_select, signed  # noqa: E402


# ---------------------------------------------------------------- PE image
class PE:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        d = self.d
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        nsec, = struct.unpack_from('<H', d, pe + 6)
        optsz, = struct.unpack_from('<H', d, pe + 20)
        opt = pe + 24
        self.base, = struct.unpack_from('<I', d, opt + 28)
        self.secs = []
        for i in range(nsec):
            s = pe + 24 + optsz + 40 * i
            name = d[s:s + 8].rstrip(b'\0').decode('latin1')
            vsize, va, rsize, roff, _, _, _, _, flags = struct.unpack_from('<IIIIIIHHI', d, s + 8)
            self.secs.append((name, self.base + va, max(vsize, rsize), roff, rsize, flags))
        self.imports = {}
        imp_rva, = struct.unpack_from('<I', d, opt + 104)
        if imp_rva:
            p = self.base + imp_rva
            while True:
                desc = self.read(p, 20)
                if not desc or desc == b'\0' * 20:
                    break
                oft, _, _, name_rva, ft = struct.unpack('<IIIII', desc)
                dll = self.cstr(self.base + name_rva, 64) or '?'
                dll = dll.rsplit('.', 1)[0].upper()
                look, slot = self.base + (oft or ft), self.base + ft
                while True:
                    e = self.u32(look)
                    if not e:
                        break
                    nm = ('#%d' % (e & 0xffff)) if e & 0x80000000 else self.cstr(self.base + e + 2, 80)
                    self.imports[slot] = '%s!%s' % (dll, nm)
                    look += 4; slot += 4
                p += 20

    def sec(self, va):
        for s in self.secs:
            if s[1] <= va < s[1] + s[2]:
                return s
        return None

    def read(self, va, n):
        s = self.sec(va)
        if not s:
            return None
        off = va - s[1]
        if off + n > s[4]:      # beyond the raw data (bss): zeros
            raw = self.d[s[3] + off:s[3] + min(off + n, s[4])] if off < s[4] else b''
            return raw + b'\0' * (n - len(raw))
        return self.d[s[3] + off:s[3] + off + n]

    def u32(self, va):
        b = self.read(va, 4)
        return struct.unpack('<I', b)[0] if b else None

    def cstr(self, va, maxlen=80):
        b = self.read(va, maxlen)
        if not b or b'\0' not in b:
            return None
        return b[:b.index(b'\0')].decode('latin1')

    def is_code(self, va):
        s = self.sec(va)
        return bool(s and s[5] & 0x20)


# ---------------------------------------------------------------- symbols
BASIC = {'u8': 1, 's8': 1, 'char': 1, 'bool': 1, 'BOOL': 4, 'u16': 2, 's16': 2, 'short': 2, 'u32': 4, 's32': 4,
         'int': 4, 'f32': 4, 'float': 4, 'long': 4, 'DWORD': 4, 'f64': 8, 'double': 8, 'u64': 8, 's64': 8}


def type_size(t):
    t = t.strip()
    m = re.match(r'(.*?)\s*\[(\w+)\]\s*$', t)
    if m:
        n = int(m.group(2), 0) if re.match(r'(0x)?\d+$', m.group(2)) else None
        e = type_size(m.group(1))
        return e * n if e and n else None
    if t.endswith('*'):
        return 4
    return BASIC.get(re.sub(r'^(const|volatile|unsigned|signed)\s+', '', t))


def rows(path):
    try:
        for l in open(path, encoding='utf-8', errors='replace'):
            if l.startswith('#') or not l.strip():
                continue
            p = l.rstrip('\n').split('\t')
            if re.match(r'[0-9A-Fa-f]{8}$', p[0]):
                yield p
    except OSError:
        return


class Syms:
    def __init__(self):
        self.fn = {}       # addr -> name
        self.proto = {}    # addr -> prototype
        self.size = {}     # addr -> Ghidra size
        self.info = {}     # addr -> (callers, callees)
        self.glob = {}     # addr -> (name, size or None)
        for p in rows(REPO + '/annotations/functions.tsv'):
            a = int(p[0], 16)
            if len(p) > 1 and p[1]:
                self.fn.setdefault(a, p[1])
            if len(p) > 2 and p[2]:
                self.proto.setdefault(a, p[2])
        for p in rows(EXPORT + 'functions.tsv'):
            a = int(p[0], 16)
            self.fn.setdefault(a, p[1])
            try:
                self.size[a] = int(p[2])
                self.info[a] = (p[3], p[4])
            except (IndexError, ValueError):
                pass
        for p in rows(FUNCMAP):
            a = int(p[0], 16)
            if a not in self.fn and len(p) > 3 and p[3]:
                self.fn[a] = p[3]
            self.size.setdefault(a, None)
        for p in rows(REPO + '/annotations/globals.tsv'):
            a = int(p[0], 16)
            if len(p) > 1 and a not in self.glob:
                self.glob[a] = (p[1], type_size(p[2]) if len(p) > 2 else None)
        self.starts = sorted(set(self.fn) | set(self.size))
        self.gaddrs = sorted(self.glob)
        # a jump-table entry has the name of its function: the larger one wins
        self.byname = {self.fn[k]: k for k in sorted(self.fn, key=lambda k: self.size.get(k) or 0)}

    def next_func(self, a):
        i = bisect.bisect_right(self.starts, a)
        return self.starts[i] if i < len(self.starts) else None

    def glob_name(self, a):
        if a in self.glob:
            return self.glob[a][0]
        i = bisect.bisect_right(self.gaddrs, a) - 1
        if i < 0:
            return None
        g = self.gaddrs[i]
        name, sz = self.glob[g]
        off = a - g
        if sz is not None:
            return '%s+%#x' % (name, off) if off < sz else None
        return '%s+%#x?' % (name, off) if off < 0x100 else None


# ---------------------------------------------------------------- helpers
def f32(bits):
    return struct.unpack('<f', struct.pack('<I', bits))[0]


def short_float(v, size=8):
    """Shortest decimal that gives exactly the same constant (size 4 = f32, 8 = f64): safe to copy into C."""
    s = repr(v)
    if size == 4:
        for digits in range(1, 10):
            s = '%.*g' % (digits, v)
            try:
                if struct.pack('<f', float(s)) == struct.pack('<f', v):
                    break
            except OverflowError:       # rounded up past FLT_MAX: needs more digits
                pass
    if 'e' not in s and '.' not in s and 'inf' not in s and 'nan' not in s:
        s += '.0'
    return s


def nice_float_imm(v):
    """Value of a 32-bit immediate that looks like a float constant, else None."""
    if not (0x3a800000 <= v < 0x4f000000 or 0xba800000 <= v < 0xcf000000):
        return None
    x = f32(v)
    for digits in range(1, 6):
        s = '%.*g' % (digits, x)
        if struct.unpack('<I', struct.pack('<f', float(s)))[0] == v:
            return short_float(float(s))
    return None


def ascii_at(pe, a):
    if pe.is_code(a) or not pe.sec(a):
        return None
    s = pe.cstr(a, 81)
    if s is None or len(s) < 2 or not all(32 <= ord(c) < 127 or c in '\n\r\t' for c in s):
        return None
    s = s.encode('unicode_escape').decode().replace('"', '\\"')
    return '"%s"' % (s[:60] + '...' if len(s) > 60 else s)


X87_INT = re.compile(r'fi(ld|st|stp|sttp|add|sub|subr|mul|div|divr|com|comp)$')
WIDTH = {'byte': 'byte', 'word': 'word', 'dword': 'dword', 'qword': 'qword', 'tbyte': 'tbyte'}


def objdump(start, end):
    out = subprocess.run(['objdump', '-d', '-M', 'intel', '--no-show-raw-insn', '--start-address=%#x' % start,
                          '--stop-address=%#x' % end, EXE], capture_output=True, text=True).stdout
    res = []
    for l in out.splitlines():
        m = re.match(r'\s*([0-9a-f]+):\t(.*)$', l)
        if m:
            res.append((int(m.group(1), 16), re.sub(r'\s+', ' ', m.group(2).strip()).replace(' ', '\t', 1)))
    return [(a, t.replace('\t', ' ')) for a, t in res]


# ---------------------------------------------------------------- main view
def resolve(arg, S):
    a = None
    if re.match(r'(0x)?[0-9a-fA-F]{5,8}$', arg):
        a = int(arg, 16)
    elif arg in S.byname:
        a = S.byname[arg]
    else:
        cands = [n for n in S.byname if arg.lower() in n.lower()]
        sys.exit('unknown function %r%s' % (arg, ('; similar: ' + ' '.join(sorted(cands)[:10])) if cands else ''))
    return a


def find_hook(a):
    pat = re.compile(r'RE_HOOK\(\s*0x0*%x\s*,\s*(\w+)\s*\)' % a, re.I)
    for path in sorted(glob.glob(REPO + '/src/**/*.c', recursive=True)):
        txt = open(path, encoding='utf-8', errors='replace').read()
        m = pat.search(txt)
        if m:
            return path, m.group(1), txt
    return None


def c_body(txt, fn):
    """(first line number, text) of the definition of fn in txt."""
    for m in re.finditer(r'^[^\n;{}#]*?\b%s\s*\(' % re.escape(fn), txt, re.M):
        i = m.end()
        depth = 1
        while i < len(txt) and depth:
            depth += {'(': 1, ')': -1}.get(txt[i], 0); i += 1
        j = i
        while j < len(txt) and txt[j] in ' \t\n':
            j += 1
        if j >= len(txt) or txt[j] != '{':
            continue
        depth = 0
        k = j
        while k < len(txt):
            depth += {'{': 1, '}': -1}.get(txt[k], 0)
            k += 1
            if depth == 0:
                break
        start = txt.rfind('\n', 0, m.start()) + 1
        # include the comment block right above the definition
        pre = txt[:start].rstrip('\n').split('\n')
        n = 0
        while pre and n < 30 and re.match(r'\s*(//|/\*|\*)', pre[-1]):
            pre.pop(); n += 1
        start2 = len('\n'.join(pre)) + 1 if n else start
        return txt.count('\n', 0, start2) + 1, txt[start2:k]
    return None


def ghidra_decomp(a):
    p = EXPORT + 'decomp/%05x/%08x.c' % (a >> 12, a)
    return open(p).read() if os.path.exists(p) else None


def main():
    args = [x for x in sys.argv[1:] if not x.startswith('--')]
    if len(args) != 1:
        sys.exit(__doc__)
    S = Syms()
    pe = PE(EXE)
    a = resolve(args[0], S)
    name = S.fn.get(a, 'fn_%08x' % a)
    nxt = S.next_func(a) or a + 0x1000
    end = a + S.size[a] if S.size.get(a) else nxt
    end = min(end, nxt)

    # pass 1: disassemble up to the next function, find jump tables and jump targets
    lines = objdump(a, nxt)
    tables = []                 # (index reg, byte table or None, count, dword table, entries)
    data = []                   # (start, end) data ranges inside the function
    for i, (ia, t) in enumerate(lines):
        if ia >= end:
            break
        m = re.match(r'jmp DWORD PTR \[(\w+)\*4\+0x([0-9a-f]+)\]$', t)
        if not m:
            continue
        reg, tbl = m.group(1), int(m.group(2), 16)
        btab, cnt, default, idx, bias = None, None, None, reg, 0
        back = lines[max(0, i - 12):i]
        names = {reg}           # the index register and the places it was loaded from
        k = len(back) - 1
        while k >= 0:
            u = back[k][1]
            mb = re.match(r'mov %sl,BYTE PTR \[(\w+)\+0x([0-9a-f]+)\]$' % reg[1], u)
            if mb and btab is None:
                idx, btab = mb.group(1), int(mb.group(2), 16)
                names.add(idx)
            mm = re.match(r'mov (\w+),(.+)$', u)
            if mm and mm.group(1) in names:
                names.add(mm.group(2))
            mc = re.match(r'cmp (?:DWORD PTR )?(.+),(0x[0-9a-f]+)$', u)
            if mc and cnt is None and (mc.group(1) in names or 'DWORD PTR ' + mc.group(1) in names):
                cnt = int(mc.group(2), 16) + 1
                names.add(mc.group(1)); names.add('DWORD PTR ' + mc.group(1))
                if k + 1 < len(back):
                    mj = re.match(r'ja 0x([0-9a-f]+)$', back[k + 1][1])
                    if mj:
                        default = int(mj.group(1), 16)
                # a bias before the cmp: switch values start at -bias
                for _, w in reversed(back[max(0, k - 4):k]):
                    mv = re.match(r'mov (.+),(\w+)$', w)
                    if mv and mv.group(1) in names:
                        names.add(mv.group(2))
                    ms = re.match(r'(add|sub) (\w+),(0x[0-9a-f]+)$', w)
                    if ms and ms.group(2) in names:
                        v = int(ms.group(3), 16)
                        v = v - (1 << 32) if v >= 0x80000000 else v
                        bias = v if ms.group(1) == 'sub' else -v
                        break
                break
            k -= 1
        if btab is not None and not cnt:     # byte table of unknown length: do not guess
            tables.append((ia, idx, btab, None, tbl, {}, None))
            continue
        if btab is not None and cnt:
            bvals = list(pe.read(btab, cnt))
            n = max(bvals) + 1
            data.append((btab, btab + cnt))
        else:
            bvals = None
            n = cnt
            if n is None:     # unbounded: take entries while they point into this function
                n = 0
                while True:
                    e = pe.u32(tbl + 4 * n)
                    if e is None or not (a <= e < nxt) or n > 512:
                        break
                    n += 1
        ent = [pe.u32(tbl + 4 * k) for k in range(n)]
        data.append((tbl, tbl + 4 * n))
        cases = {}
        for v in range(cnt if cnt else n):
            kk = bvals[v] if bvals else v
            cases.setdefault(ent[kk], []).append(v + bias)
        tables.append((ia, idx, btab, cnt, tbl, cases, default))
        for e in ent:
            if e and end <= e < nxt:
                end = max(end, e + 1)
    # extend the end over jump targets past the Ghidra size (stays below the next function)
    targets = set()
    changed = True
    while changed:
        changed = False
        for ia, t in lines:
            if ia >= end:
                break
            if any(s <= ia < e for s, e in data):
                continue
            m = re.match(r'(j\w+|loop\w*) 0x([0-9a-f]+)$', t)
            if m:
                tgt = int(m.group(2), 16)
                if a <= tgt < nxt:
                    targets.add(tgt)
                    if tgt >= end:
                        end = tgt + 1; changed = True
    for tb in tables:
        targets.update(tb[5])
    # end: last instruction before `end` that is code; then skip trailing padding
    code = []
    for ia, t in lines:
        if ia >= end and ia not in targets:
            # past the Ghidra size: keep going only while the code falls through (size too short)
            if not code or re.match(r'(ret|jmp)\b', code[-1][1]) or any(s <= ia < e for s, e in data):
                break
        if any(s <= ia < e for s, e in data):
            continue
        code.append((ia, t))
    while code and re.match(r'(int3|nop|lea esi,\[esi\+(eiz\*1\+)?0x0\]|xchg ax,ax)$', code[-1][1]):
        code.pop()
    real_end = max([code[-1][0] + 1] + [e for _, e in data]) if code else end

    rets = sorted({t[4:] or '0' for _, t in code if t.startswith('ret')}, key=lambda s: int(s, 0))
    proto = S.proto.get(a)
    gd = ghidra_decomp(a)
    gsig = None
    if gd:
        for l in gd.split('\n'):
            if '(' in l and not l.lstrip().startswith(('/', '*')):
                gsig = l.strip(); break
    conv = None
    for p in (proto, gsig):
        m = re.search(r'__(cdecl|stdcall|fastcall|thiscall)', p or '')
        if m:
            conv = m.group(1); break
    hook = find_hook(a)
    size = S.size.get(a)
    print('%s @ %#x  size %s  %s  ret %s' % (name, a, '%#x' % size if size else '?(%#x)' % (real_end - a),
                                           conv or '?', '/'.join(rets) or 'none'))
    print('proto: %s' % (proto or gsig or '?'))
    if a in S.info:
        print('callers %s, callees %s' % S.info[a], end='')
    print('; hooked: %s:%s' % (os.path.relpath(hook[0], REPO), hook[1]) if hook else '; not hooked')

    # pass 2: render
    def name_of(v):
        if v in S.fn and pe.is_code(v):
            return S.fn[v]
        for ds, de in data:
            if ds <= v < de:
                return 'T%04x' % (v - a) if v == ds else 'T%04x+%#x' % (ds - a, v - ds)
        if a <= v < nxt and pe.is_code(v):
            return 'L%04x' % (v - a)
        if v in pe.imports:
            return '[%s]' % pe.imports[v]
        if pe.is_code(v):
            return None
        return S.glob_name(v)

    out = []
    for i, (ia, t) in enumerate(code):
        mn, _, ops = t.partition(' ')
        note = []
        # jumps and calls with direct targets
        m = re.match(r'0x([0-9a-f]+)$', ops)
        if m and (mn.startswith('j') or mn.startswith('loop') or mn == 'call'):
            tgt = int(m.group(1), 16)
            if a <= tgt < nxt and mn != 'call':
                ops = 'L%04x' % (tgt - a)
            else:
                ops = S.fn.get(tgt, ops if not (a <= tgt < nxt) else 'L%04x' % (tgt - a))
        else:
            ops = ops.replace(' PTR ', ' ')
            ops = re.sub(r'\b(BYTE|WORD|DWORD|QWORD|TBYTE)\b', lambda mm: mm.group(1).lower(), ops)
            # x87 widths
            if mn.startswith('f') and mn not in ('fldcw', 'fnstcw', 'fstcw', 'fnstsw', 'fstsw', 'fldenv', 'fnstenv',
                                                 'fnsave', 'frstor', 'fbld', 'fbstp'):
                isint = bool(X87_INT.match(mn))
                ops = re.sub(r'\b(word|dword|qword|tbyte)\b',
                             lambda mm: ({'word': 'i16', 'dword': 'i32', 'qword': 'i64'} if isint else
                                         {'dword': 'f32', 'qword': 'f64', 'tbyte': 'f80'}).get(mm.group(1), mm.group(1)),
                             ops)
                mm = re.search(r'(f32|f64) ds:0x([0-9a-f]+)', ops)
                if mm:
                    va = int(mm.group(2), 16)
                    b = pe.read(va, 8)
                    sec = pe.sec(va)
                    ro = sec and not sec[5] & 0x80000000
                    init = sec and va - sec[1] + 8 <= sec[4]
                    if b and (ro or (init and va not in S.glob)):
                        v = struct.unpack('<f', b[:4])[0] if mm.group(1) == 'f32' else struct.unpack('<d', b)[0]
                        note.append('=' + short_float(v, 4 if mm.group(1) == 'f32' else 8) + ('' if ro else '?'))
            # absolute addresses -> names; immediates -> strings/floats
            def sub_addr(mm):
                v = int(mm.group(0), 16)
                if v < 0x400000 or v >= 0x800000:
                    return mm.group(0)
                n = name_of(v)
                return n or mm.group(0)
            ops = re.sub(r'(?:\b[cdefgs]s:)?ds:(0x[0-9a-f]+)', r'[\1]', ops)
            ops2 = re.sub(r'0x[0-9a-f]{6,8}\b', sub_addr, ops)
            imm = re.search(r'(?:^|,)0x([0-9a-f]+)$', ops)
            if imm and not ops.startswith('['):
                v = int(imm.group(1), 16)
                s = ascii_at(pe, v) if 0x400000 <= v < 0x800000 else None
                if s:
                    note.append(s)
                fv = nice_float_imm(v)
                if fv:
                    note.append(fv + 'f?')
            ops = ops2
        sel = mask_select(code, i, partial_only=False)
        if sel:
            k, m1, wrong, width = sel
            if width == 32:
                note.append('select: 0 -> %s, -1 -> %s' % (signed(k), signed(m1)))
            else:
                note.append('MASK! 0 -> %s, -1 -> %s (NOT %s)' % (signed(k), signed(m1), signed(wrong)))
        lab = 'L%04x:' % (ia - a) if ia in targets else ' %04x ' % (ia - a)
        out.append([lab, mn, ops, note])
        for tb in tables:
            if tb[0] == ia:
                _, idx, btab, cnt, tbl, cases, default = tb
                hdr = '        ; switch %s: %s entries%s' % (idx, cnt if cnt else '?', ' via byte table' if btab else '')
                if default:
                    hdr += ', default -> L%04x' % (default - a)
                out.append([hdr])
                items = []
                for tgt, vals in sorted(cases.items(), key=lambda kv: kv[1][0]):
                    rng, s = [], vals[0]
                    for p, q in zip(vals, vals[1:] + [None]):
                        if q != p + 1:
                            rng.append(('%#x' % s) if s == p else '%#x-%#x' % (s, p))
                            if q is not None:
                                s = q
                    lbl = 'L%04x' % (tgt - a) if a <= tgt < nxt else '%#x' % tgt
                    items.append('%s->%s' % (','.join(rng), lbl))
                row = '        ;  '
                for it in items:
                    if len(row) + len(it) > 110:
                        out.append([row]); row = '        ;  '
                    row += ' ' + it
                out.append([row])
    if data:
        out.append(['        ; data: ' + ', '.join('%04x-%04x' % (s - a, e - a) for s, e in sorted(data))])

    # collapse runs of identical instructions
    raw = '--raw' in sys.argv
    i = 0
    while i < len(out):
        r = out[i]
        if len(r) == 1:
            print(r[0]); i += 1; continue
        j = i + 1
        while not raw and j < len(out) and len(out[j]) > 1 and out[j][1:] == r[1:] and not out[j][0].startswith('L'):
            j += 1
        text = '%s %-6s %s' % (r[0], r[1], r[2])
        if r[3]:
            text = '%-40s ; %s' % (text, '  '.join(r[3]))
        print(text.rstrip())
        if j - i > 2:
            print('       (same x%d more, to %04x)' % (j - i - 1, int(out[j - 1][0].strip(' :L'), 16)))
            i = j
        else:
            i += 1

    if '--c' in sys.argv:
        print()
        if hook:
            b = c_body(hook[2], hook[1])
            if b:
                print('// %s:%d' % (os.path.relpath(hook[0], REPO), b[0]))
                print(b[1])
            else:
                print('// %s: definition of %s not found' % (os.path.relpath(hook[0], REPO), hook[1]))
        else:
            print('// no RE_HOOK for %#x in src/' % a)
    if '--ghidra' in sys.argv:
        print()
        print(gd if gd else '// no Ghidra decompile for %#x in the export' % a)


if __name__ == '__main__':
    main()
