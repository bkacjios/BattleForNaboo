#!/usr/bin/env python3
"""Writes what compare.c has to know about every function.   describe.py types OUT | describe.py code PROGRAM HOOKS OUT

types   from the source (libclang): parameters, results, records and globals
code    from the machine code of the original and of ours: who calls what, the original's blocks and constants"""
import collections, concurrent.futures, os, re, struct, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import check_records as cr
from check_records import K, T, ROOT, strip

EXE = os.environ.get('BFN_EXE') or str(ROOT.parent / 'work/bin/bfn_game.exe')
BASE, DATA, END = 0x400000, 0x51A000, 0x62B000


# ---- types ----

class Types:
    """Records as strings with one letter for every 4 bytes: f float, p pointer, i s32, h two s16, b four bytes, g anything."""

    def __init__(self):
        self.ids, self.rows = {}, []

    def words(self, t, out, off, depth=0):
        t = t.get_canonical()
        size = t.get_size()
        if size <= 0 or depth > 8:
            return
        w = off // 4
        if t.kind == T.CONSTANTARRAY:
            e = t.element_type.get_canonical()
            n = e.get_size()
            if n == 1 and size >= 4:
                return                          # u8 unk[..]: anything
            for i in range(min(t.element_count, 0x1000 // max(n, 1))):
                self.words(e, out, off + i * n, depth + 1)
        elif t.kind == T.RECORD:
            for f in t.get_fields():
                o = t.get_offset(f.spelling) if f.spelling else f.get_field_offsetof()
                if o >= 0 and not f.is_bitfield():
                    self.words(f.type, out, off + o // 8, depth + 1)
        elif w < len(out):
            if t.kind == T.FLOAT:
                out[w] = ('f', 0)
            elif t.kind == T.DOUBLE:
                out[w] = ('d', 0)
                if w + 1 < len(out):
                    out[w + 1] = ('D', 0)
            elif t.kind == T.POINTER:
                out[w] = ('p', self.target(t))
            else:
                out[w] = ({1: 'b', 2: 'h'}.get(size, 'i'), 0)

    def target(self, t):
        """The id of the type a pointer leads to, 0 = unknown."""
        p = t.get_pointee().get_canonical()
        if p.kind in (T.FUNCTIONPROTO, T.FUNCTIONNOPROTO, T.VOID) or p.get_size() <= 0:
            return 0
        return self.add(p)

    def add(self, t):
        t = t.get_canonical()
        key = re.sub(r'\b(const|volatile) ', '', t.spelling)
        if t.kind == T.RECORD:
            key += f' {t.get_declaration().location.file}:{t.get_declaration().location.line}'
        if key not in self.ids:
            self.ids[key] = len(self.rows) + 1
            size = min(t.get_size(), 0x4000)
            row = [t.get_size(), None]
            self.rows.append(row)
            out = [('g', 0)] * max((size + 3) // 4, 1)
            self.words(t, out, 0)
            row[1] = out
        return self.ids[key]

    def param(self, t):
        c = t.get_canonical()
        if c.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
            e = c.element_type.get_canonical()
            return f'p:{self.add(e)}:{e.get_size()}:0'
        if c.kind == T.POINTER:
            p = c.get_pointee()
            known = self.target(c)
            size = p.get_canonical().get_size() if known else 0
            if p.get_canonical().kind in (T.CHAR_S, T.CHAR_U, T.SCHAR):
                size = -1                       # text
            return f'p:{known}:{size}:{int(p.is_const_qualified())}'
        if c.kind == T.RECORD:
            return f's:{self.add(c)}'
        size = c.get_size()
        return {T.FLOAT: 'f4', T.DOUBLE: 'f8', T.LONGDOUBLE: 'f12', T.VOID: 'v'}.get(c.kind, f'i{max(size, 0)}')


def windows_files():
    return [p for p in sorted((ROOT / 'src').rglob('*.c')) if cr.NOT_LINUX.search(str(p)) or p.name == 'pc_registry.c']


def scan(path):
    rel = str(path.relative_to(ROOT))
    text = path.read_text()
    hooks = collections.defaultdict(list)
    for m in re.finditer(r'^RE_HOOK\((0x\w+), (\w+)\)', text, re.M):
        hooks[m[2]].append(int(m[1], 16))
    hook = re.sub(r'(#define RE_HOOK\(addr, fn\)) __asm__.*', r'\1', (ROOT / 'src/re/hook.h').read_text())
    args = [a for a in cr.ARGS if a not in ('-DRE_FIXES', '-DRE_ENHANCEMENTS', '-DRE_NO_CD', '-DRE_SDL', '-DRE_MODERN_RENDERER')]
    if path in windows_files():
        args = ['--target=i686-w64-mingw32'] + [a for a in args if a not in ('-m32', '-Isrc/linux/include')] + ['-isystem', '/usr/i686-w64-mingw32/include']
    # Globals are macros: a declaration of each one's type at the end of the file, for the parser to resolve.
    globs = re.findall(r'^#define (\w+)\s+RE_(GLOBAL|ARRAY)\((0x\w+), ([^()]+?)\)\s*(?://.*|/\*.*)?$', text, re.M)
    for a, t in re.findall(r'^RE_VAR\((0x\w+), (.*), \w+\);', text, re.M):
        elem = re.sub(r'\[\w+\]$', '', t)
        globs.append(('', 'GLOBAL' if elem == t else 'ARRAY', a, elem))
    extra = ''.join(f'\nextern __typeof__({t}) re_glob_{a}_{k};' for _, k, a, t in globs)
    tu = cr.ci.Index.create().parse(str(path), args, unsaved_files=[
        (str(path), text + extra), ('src/re/hook.h', hook), ('./src/re/hook.h', hook), (str(ROOT / 'src/re/hook.h'), hook)])
    for d in tu.diagnostics:
        if d.severity >= cr.ci.Diagnostic.Error:
            print(rel, d.spelling)
            break
    types, funcs, rooms, names, gl, callers = Types(), [], [], {}, [], {}

    def walk(c, fn):
        for k in c.get_children():
            inner = fn
            if k.kind == K.VAR_DECL and k.spelling.startswith('re_glob_'):
                _, _, a, kind = k.spelling.split('_')
                gl.append((int(a, 16), kind, types.add(k.type)))
            if k.kind == K.FUNCTION_DECL:
                asm = next((a.spelling for a in k.get_children() if a.kind == K.ASM_LABEL_ATTR), '')
                m = re.search(r're_fn_0x(\w+)', asm)
                if m:
                    names[k.spelling] = int(m[1], 16)
                if k.is_definition():
                    inner = k.spelling
                    for a in hooks.get(k.spelling, ()):
                        cc = re.search(r'\b(fastcall|thiscall|stdcall)\b', k.type.spelling)
                        funcs.append((a, k.spelling, cc[1] if cc else 'cdecl', types.param(k.result_type),
                                      [types.param(p.type) + (':u' if p.spelling.startswith('unused') else '') for p in k.get_arguments()], rel, k.location.line))
            elif k.kind == K.CALL_EXPR and k.referenced is not None and k.referenced.kind == K.FUNCTION_DECL:
                callers.setdefault(k.referenced.spelling, set()).add(inner)
                for i, a in enumerate(k.get_arguments()):
                    r = cr.room(a)
                    e = strip(a)
                    if r and e.kind == K.UNARY_OPERATOR and strip(next(e.get_children())).kind == K.ARRAY_SUBSCRIPT_EXPR:
                        r = max(e.type.get_canonical().get_pointee().get_size(), 0)     # one element, not the array
                    if r:
                        rooms.append((inner, k.referenced.spelling, i, r))
            walk(k, inner)

    walk(tu.cursor, None)
    for n, a in hooks.items():
        names[n] = a[0]
    # What a helper without an address in the original hands over counts for the functions that call it.
    def owners(name, seen):
        if name in names:
            return {names[name]}
        return set().union(*(owners(c, seen | {name}) for c in callers.get(name, ()) if c not in seen and c), set())
    rooms = [(o, names.get(d, d), i, r) for c, d, i, r in rooms for o in owners(c, {c})]
    return types.ids, types.rows, funcs, rooms, gl


def write_types(out):
    files = [p for p in sorted((ROOT / 'src').rglob('*.c')) if 'RE_HOOK(' in p.read_text() and not str(p.relative_to(ROOT)).startswith(cr.SKIP)]
    with concurrent.futures.ProcessPoolExecutor(4) as pool:
        results = list(pool.map(scan, files, chunksize=4))
    ids, rows, lines, seen, where = {}, [], [], {}, {}
    for lids, lrows, funcs, rooms, gl in results:   # the ids of all files become one list
        to = {0: 0}
        fresh = []
        for key, i in lids.items():
            if key not in ids:
                rows.append(None)
                ids[key] = len(rows)
                fresh.append((ids[key], i))
            to[i] = ids[key]
        for new, i in fresh:
            size, words = lrows[i - 1]
            rows[new - 1] = (size, [(k, to[p]) for k, p in words])
        fix = lambda p: re.sub(r'^([ps]):(\d+)', lambda m: f'{m[1]}:{to[int(m[2])]}', p)
        for a, name, cc, ret, ps, rel, line in funcs:
            lines.append(f'F {a:x} {name} {cc} {rel}:{line} {fix(ret)} {" ".join(map(fix, ps))}'.rstrip())
        for r in rooms:
            seen[r[:3]] = min(seen.get(r[:3], 1 << 30), r[3])
        for a, name, *_ in funcs:
            where.setdefault(name, []).append(a)
        for a, kind, t in gl:
            lines.append(f'G {a:x} {kind} {to[t]}')
    with open(out, 'w') as f:
        for i, (size, words) in enumerate(rows, 1):
            f.write(f'T {i} {size} {"".join(k for k, _ in words)} {" ".join(str(p) for k, p in words if k == "p")}'.rstrip() + '\n')
        f.write('\n'.join(sorted(set(lines))) + '\n')
        for (c, d, i), r in seen.items():
            for to in [d] if isinstance(d, int) else where.get(d, []):
                f.write(f'R {c:x} {to:x} {i} {r}\n')
    print(f'{len(rows)} types, {sum(l[0] == "F" for l in lines)} functions, {len(seen)} records handed over')


# ---- code ----

def write_code(program, hookfile, out):
    import capstone
    from capstone import x86
    from elftools.elf.elffile import ELFFile
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    md.detail = True
    f = open(EXE, 'rb').read()
    pe = struct.unpack_from('<I', f, 60)[0]
    opt = struct.unpack_from('<H', f, pe + 20)[0]
    image = bytearray(0x22D000)
    for i in range(struct.unpack_from('<H', f, pe + 6)[0]):
        vs, va, rs, ro = struct.unpack_from('<IIII', f, pe + 24 + opt + 40 * i + 8)
        if va + rs <= len(image):
            image[va:va + rs] = f[ro:ro + rs]
    word = lambda a: struct.unpack_from('<I', image, a - BASE)[0]
    ours, rel = {}, {}
    for l in open(hookfile):
        a, b, n = l.split()
        ours[int(a, 16)] = int(b, 16)
    back = {b: a for a, b in ours.items()}

    def resolve(a):
        while a not in ours and BASE + 0x1000 <= a < DATA and image[a - BASE] == 0xE9:
            a = (a + 5 + struct.unpack_from('<i', image, a - BASE + 1)[0]) & 0xffffffff
        return a

    sizes = {}
    for l in open(ROOT.parent / 'analysis/ghidra/export/game/functions.tsv'):
        r = l.split('\t')
        if re.fullmatch('[0-9a-f]{8}', r[0]):
            sizes[int(r[0], 16)] = int(r[2])
    starts = sorted(set(sizes) | set(ours))

    def original(a):
        """calls, blocks and constants, following the code from its entry; jump tables in .text included"""
        nxt = next((s for s in starts if s > a), DATA)
        limit = min(nxt, a + max(sizes.get(a, 0) + 0x40, 0x10)) if a in sizes else nxt
        calls, leaders, consts, data, todo, seen = collections.Counter(), {a}, set(), set(), [a], set()
        while todo:
            at = todo.pop()
            while a <= at < limit and at not in seen:
                ins = next(md.disasm(bytes(image[at - BASE:at - BASE + 16]), at), None)
                if ins is None:
                    break
                seen.add(at)
                nx = at + ins.size
                op = ins.operands
                for o in op:
                    if o.type == x86.X86_OP_IMM and not ins.group(x86.X86_GRP_JUMP) and not ins.group(x86.X86_GRP_CALL):
                        v = o.imm & 0xffffffff
                        if not BASE <= v < END:
                            consts.add(v)
                        elif v >= 0x51D000:
                            data.add(v)
                    if o.type == x86.X86_OP_MEM and 0x51D000 <= o.mem.disp < END:
                        data.add(o.mem.disp)
                if ins.id == x86.X86_INS_CALL:
                    if op[0].type == x86.X86_OP_IMM:
                        calls[resolve(op[0].imm)] += 1
                elif ins.id == x86.X86_INS_JMP:
                    if op[0].type == x86.X86_OP_IMM:
                        if a <= op[0].imm < limit:
                            leaders.add(op[0].imm); todo.append(op[0].imm)
                        else:
                            calls[resolve(op[0].imm)] += 1
                    elif op[0].type == x86.X86_OP_MEM and op[0].mem.scale == 4 and BASE < op[0].mem.disp < DATA:
                        t = op[0].mem.disp
                        while a <= word(t) < limit and word(t) not in (0,):
                            leaders.add(word(t)); todo.append(word(t)); t += 4
                    break
                elif ins.group(x86.X86_GRP_JUMP):
                    if a <= op[0].imm < limit:
                        leaders.add(op[0].imm); todo.append(op[0].imm)
                    else:
                        calls[resolve(op[0].imm)] += 1
                    leaders.add(nx)
                elif ins.id in (x86.X86_INS_RET, x86.X86_INS_INT3):
                    break
                at = nx
        return calls, sorted(x for x in leaders if x in seen), consts, data

    elf = ELFFile(open(program, 'rb'))
    text = elf.get_section_by_name('.text')
    tb, tv = text.data(), text['sh_addr']
    syms = {}
    for s in elf.get_section_by_name('.symtab').iter_symbols():
        if s['st_info']['type'] == 'STT_FUNC' and s['st_size']:
            syms.setdefault(s['st_value'], (s.name, s['st_size']))
    first, last = min(ours.values()), max(ours.values())
    cache = {}

    def mine(a):
        """the functions with an address in the original that the code at a calls, helpers without one included"""
        if a in cache:
            return cache[a]
        cache[a] = calls = collections.Counter()
        if a not in syms or not first <= a <= last:
            return calls
        for ins in md.disasm(tb[a - tv:a - tv + syms[a][1]], a):
            for o in ins.operands:
                if o.type != x86.X86_OP_IMM:
                    continue
                t = o.imm & 0xffffffff
                if a <= t < a + syms[a][1]:
                    continue
                if t in back:
                    calls[back[t]] += 1
                elif BASE + 0x1000 <= t < DATA:
                    if resolve(t) in ours:
                        calls[resolve(t)] += 1
                elif ins.id in (x86.X86_INS_CALL, x86.X86_INS_JMP) and t in syms:
                    calls.update(mine(t))
        return calls

    orig = {a: original(a) for a in ours}

    def closure(a):
        """Functions that have to run for real in a comparison of a, because the two versions differ in where they are
        called (one of them was compiled into the caller). What those call themselves counts for the caller then."""
        real = set()
        while True:
            left, right = collections.Counter(), collections.Counter()
            for x in {a} | real:
                left.update(orig[x][0])
                right.update(mine(ours[x]))
            new = {t for t in set(left) | set(right) if t in ours and t != a and t not in real and left[t] != right[t]
                   and (not left[t] or not right[t] or not (set(orig[t][0]) & set(ours)))}
            if not new or len(real) > 60:
                return real
            real |= new

    with open(out, 'w') as o:
        for a in sorted(ours):
            _, blocks, consts, data = orig[a]
            if data:
                o.write(f'D {a:x} {" ".join(f"{x:x}" for x in sorted(data))}\n')
            o.write(f'B {a:x} {" ".join(f"{x:x}" for x in blocks)}\n')
            if consts:
                o.write(f'C {a:x} {" ".join(f"{x:x}" for x in sorted(consts))}\n')
            real = closure(a)
            if real:
                o.write(f'P {a:x} {" ".join(f"{x:x}" for x in sorted(real))}\n')
        libs = collections.Counter(t for a in ours for t in orig[a][0] if t not in ours)
        o.write(''.join(f'# library {t:x} {n}\n' for t, n in libs.most_common()))
    print(f'{len(ours)} functions compared, {sum(len(orig[a][1]) for a in ours)} blocks')


def imports():
    """(slot, name) of everything the original gets from Windows"""
    f = open(EXE, 'rb').read()
    pe = struct.unpack_from('<I', f, 60)[0]
    opt = struct.unpack_from('<H', f, pe + 20)[0]
    secs = [struct.unpack_from('<IIII', f, pe + 24 + opt + 40 * i + 8) for i in range(struct.unpack_from('<H', f, pe + 6)[0])]
    off = lambda r: next(ro + r - va for vs, va, rs, ro in secs if va <= r < va + max(vs, rs))
    text = lambda r: f[off(r):f.index(b'\0', off(r))].decode()
    d = off(struct.unpack_from('<I', f, pe + 24 + 104)[0])
    while True:
        look, _, _, name, iat = struct.unpack_from('<5I', f, d)
        if not name:
            return
        d += 20
        i = 0
        while True:
            v = struct.unpack_from('<I', f, off(look or iat) + 4 * i)[0]
            if not v:
                break
            yield BASE + iat + 4 * i, text(name).lower(), (f'ordinal{v & 0xffff}' if v >> 31 else text(v + 2))
            i += 1


def write_imports(out, wanted):
    """The thunks of the imports: the same number for the original's slot and for our call by name."""
    lib = '/usr/i686-w64-mingw32/lib/lib%s.a'
    pops = {}
    for l in ('kernel32', 'user32', 'gdi32', 'advapi32', 'winmm', 'ddraw', 'dinput', 'dsound', 'ole32', 'shell32', 'version'):
        if os.path.exists(lib % l):
            for m in re.finditer(r' T _(\w+)@(\d+)$', subprocess.run(['i686-w64-mingw32-nm', lib % l], capture_output=True, text=True).stdout, re.M):
                pops[m[1]] = int(m[2])
    pops.update(ordinal1=12, ordinal2=8)       # DirectSoundCreate, DirectSoundEnumerateA
    names = {}
    slots = []
    for slot, _, name in imports():
        names.setdefault(name, len(names))
        slots.append((slot, names[name]))
    for n in open(wanted).read().split():
        if n in pops:
            names.setdefault(n, len(names))
    absent = {}                                 # functions that only the Windows build has: stubs without a version of ours
    for p in windows_files():
        absent.update((m[2], m[1]) for m in re.finditer(r'^RE_HOOK\((0x\w+), (\w+)\)', p.read_text(), re.M))
    missing = set(open(wanted).read().split())
    for p in (ROOT / 'src/dx_glue').glob('*.c'):
        absent.update((m[2], m[1]) for m in re.finditer(r'^RE_HOOK\((0x\w+), (\w+)\)', p.read_text(), re.M) if m[2] in missing)
    with open(out, 'w') as o:
        o.write('// Made by describe.py\n.section .note.GNU-stack,"",@progbits\n.text\n')
        for n, i in names.items():
            o.write(f'.globl {n}\n{n}: pushl $(0x2000+{i})\njmp stub_common\n')
        for n, a in absent.items():
            o.write(f'.globl {n}\n{n}: jmp {a}\n')
        o.write('.section .rodata\n.globl absent_functions\nabsent_functions:\n' + ''.join(f'.long {a},1f\n.section .rodata.str\n1: .asciz "{n}"\n.section .rodata\n' for n, a in absent.items()) + '.long 0,0\n')
        o.write('.section .rodata\n.globl import_slots\nimport_slots:\n' + ''.join(f'.long {s:#x},{i}\n' for s, i in slots) + '.long 0,0\n')
        o.write('.globl import_info\nimport_info:\n' + ''.join(f'.long 1f,{pops.get(n, 0)},{n}\n.section .rodata.str\n1: .asciz "{n}"\n.section .rodata\n' for n in names) + '.long 0,0,0\n')
    print(f'{len(names)} imports, without a size: {[n for n in names if n not in pops]}')


if __name__ == '__main__':
    os.chdir(ROOT)
    {'types': write_types, 'code': write_code, 'imports': write_imports}[sys.argv[1]](*sys.argv[2:])
