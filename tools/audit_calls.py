#!/usr/bin/env python3
"""Compares every RE_FUNC declaration with the stack bytes the original function pops (its `ret N`).

    tools/audit_calls.py [FILES...]     default: all of src/

A wrong number of stack arguments shifts the caller's stack: usually a crash some calls later.

Also finds functions that are declared or defined as void although a caller in the original reads the result."""
import pathlib, re, struct, sys
import capstone

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXE = (ROOT.parent / 'work/bin/bfn_game.exe').read_bytes()
BASE, TEXT, END = 0x400000, 0x401000, 0x51940E
pe = struct.unpack_from('<I', EXE, 60)[0]
SECTIONS = [struct.unpack_from('<8sIIII', EXE, pe + 24 + struct.unpack_from('<H', EXE, pe + 20)[0] + 40 * i)
            for i in range(struct.unpack_from('<H', EXE, pe + 6)[0])]
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)


def code(addr, n):
    for _, vsize, va, size, off in SECTIONS:
        if va <= addr - BASE < va + size:
            return EXE[off + addr - BASE - va:off + addr - BASE - va + n]
    return b''


def popped(addr):
    """Stack bytes popped by the function, None if unknown. Follows all jumps, tail jumps included."""
    todo, seen, found = [addr], set(), set()
    while todo and len(seen) < 6000:
        a = todo.pop()
        while a not in seen and TEXT <= a < END:
            seen.add(a)
            i = next(md.disasm(code(a, 16), a), None)
            if i is None:
                break
            if i.mnemonic == 'ret':
                found.add(int(i.op_str, 16) if i.op_str else 0)
                break
            if i.mnemonic.startswith('j'):
                if not i.op_str.startswith('0x'):
                    break               # jump table or import
                todo.append(int(i.op_str, 16))
                if i.mnemonic == 'jmp':
                    break
            a += i.size
    return found.pop() if len(found) == 1 else None


def split(params):
    out, depth, cur = [], 0, ''
    for c in params:
        depth += (c == '(') - (c == ')')
        if c == ',' and depth == 0:
            out.append(cur.strip()); cur = ''
        else:
            cur += c
    out.append(cur.strip())
    return [p for p in out if p and p != 'void']


def stack_bytes(cc, params):
    """What a callee with this convention pops, None if a type's size is not known here."""
    if cc == '__cdecl':
        return 0
    regs = {'__fastcall': 2, '__thiscall': 1, '__stdcall': 0}[cc]
    total = 0
    for p in params:
        if p == '...':
            return 0
        if '*' in p or '[' in p:
            size, integer = 4, True
        else:
            t = re.sub(r'\bconst\b|\bstruct\b', '', p).split()[0]
            if t in ('f32', 'float'):
                size, integer = 4, False
            elif t in ('f64', 'double', 'u64', 's64'):
                size, integer = 8, False
            elif t in ('HalVec3', 'HalMatrix', 'ObjFrame'):
                return None
            else:
                size, integer = 4, True
        if integer and regs:
            regs -= 1
        else:
            total += size
    return total


def call_sites():
    """{function: [address behind a call of it]}; calls through the jump table count for the function behind it."""
    text = code(TEXT, END - TEXT)
    at = lambda o: TEXT + o + 5 + struct.unpack_from('<i', text, o + 1)[0]
    jumps = {TEXT + o: at(o) for o in range(len(text) - 5) if text[o] == 0xe9 and TEXT + o < 0x404100}
    sites = {}
    for o in range(0x3100, len(text) - 5):
        if text[o] == 0xe8 and TEXT <= at(o) < END:
            to = at(o)
            for _ in range(3):
                to = jumps.get(to, to)
            sites.setdefault(to, []).append(TEXT + o + 5)
    return sites


def reads_result(a):
    """Whether the code from a on reads eax before it sets it, or pops a float it did not push."""
    for _ in range(12):
        i = next(md.disasm(code(a, 16), a), None)
        if i is None or i.mnemonic[0] == 'j' or i.mnemonic in ('call', 'ret', 'int3'):
            return False                # a jump or the caller's own return: not known
        if i.mnemonic.startswith('f'):
            return i.mnemonic in ('fcomp', 'fcom', 'fmul', 'fadd', 'fsub', 'fsubr', 'fdiv', 'fdivr', 'fabs', 'fchs', 'fst') or \
                i.mnemonic == 'fstp' and i.op_str != 'st(0)'
        read, written = i.regs_access()
        names = lambda rs: {i.reg_name(r) for r in rs}
        if i.mnemonic in ('xor', 'sub') and len(set(i.op_str.replace(' ', '').split(','))) == 1:
            read = []
        if (i.mnemonic, i.op_str) in (('and', 'eax, 0'), ('or', 'eax, 0xffffffff'), ('and', 'ax, 0'), ('or', 'ax, 0xffff')):
            read = []
        if names(read) & {'eax', 'ax', 'al', 'ah'}:
            return True
        if names(written) & {'eax', 'ax', 'al'}:
            return False
        a += i.size
    return False


def check_void(files):
    md.detail = True
    texts = {f: re.sub(r'//[^\n]*|/\*.*?\*/', '', f.read_text(), flags=re.S) for f in files}
    hooks, void = {}, {}
    for f, t in texts.items():
        for m in re.finditer(r'RE_HOOK\(0x([0-9A-F]{8}),\s*(\w+)\)', t):
            d = re.search(r'^(?:static )?(\w[\w ]*\**)\s*(?:__\w+)\s+%s\s*\(' % m[2], t, re.M)
            hooks[int(m[1], 16)] = (m[2], d and d[1].strip(), f)
            if d and d[1].strip() == 'void':
                void[int(m[1], 16)] = (m[2], f)
        for m in re.finditer(r'RE_FUNC\(0x([0-9A-F]{8}),\s*void\s*,\s*__\w+\s*,\s*(\w+)', t):
            void.setdefault(int(m[1], 16), (m[2], f))
    for a, h in hooks.items():
        if h[1] != 'void':
            void.pop(a, None)               # some callers may ignore the result
    errors = 0
    for f, t in texts.items():
        for m in re.finditer(r'RE_FUNC\(0x([0-9A-F]{8}),\s*([^,]+?)\s*,', t):
            h = hooks.get(int(m[1], 16))
            if h and h[1] == 'void' and m[2] != 'void':
                errors += 1
                print(f'  ERR {m[1]} {h[0]}: defined as void in {h[2]}, used as {m[2]} in {f}')
    sites = call_sites()
    for a, (name, f) in sorted(void.items()):
        bad = [c for c in sites.get(a, []) if reads_result(c)]
        if bad:
            errors += 1
            print(f'  ERR {a:08x} {name}: void, but the original reads its result at {bad[0]:08x} ({len(bad)} of {len(sites[a])} calls)  ({f})')
    print(f'results: {len(void)} void functions, {errors} errors')
    return errors


def main():
    files = [pathlib.Path(f) for f in sys.argv[1:] if f.endswith(('.c', '.h'))] or sorted((ROOT / 'src').rglob('*.[ch]'))
    n = errors = 0
    pat = re.compile(r'^\s*RE_FUNC\(\s*0x([0-9A-Fa-f]{8})\s*,\s*(.*?)\s*,\s*(__\w+)\s*,\s*(\w+)\s*,\s*\((.*?)\)\s*\)\s*;', re.S | re.M)
    for f in files:
        text = re.sub(r'//[^\n]*|/\*.*?\*/', '', f.read_text(), flags=re.S)
        for m in pat.finditer(text):
            addr, cc, name = int(m[1], 16), m[3], m[4]
            want, have = popped(addr), stack_bytes(cc, split(m[5]))
            n += 1
            if want is not None and have is not None and want != have:
                errors += 1
                print(f'  ERR {addr:08x} {name}: declared with {have:#x} stack bytes, the original pops {want:#x}  ({f})')
    print(f'calls: {n} outside functions, {errors} errors')
    errors += check_void(files)
    return errors != 0


if __name__ == '__main__':
    sys.exit(main())
