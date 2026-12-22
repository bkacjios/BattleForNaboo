#!/usr/bin/env python3
"""Compares every RE_FUNC declaration with the stack bytes the original function pops (its `ret N`).

    tools/audit_calls.py [FILES...]     default: all of src/

A wrong number of stack arguments shifts the caller's stack: usually a crash some calls later."""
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
    return errors != 0


if __name__ == '__main__':
    sys.exit(main())
