#!/usr/bin/env python3
"""Compares what a caller hands to a function with what the function expects to find there.

    tests/check_records.py [-v]     exit code 1 if something does not fit

Files declare the functions of others on their own (RE_FUNC), so the compiler cannot see when a caller's record is shorter
than the one the function reads or fills in. For every call through a pointer to a variable, the variable must be at
least as large as the record in the function's definition; what it gets in registers must be passed, too.
Exceptions that were looked at: tests/check_records.ok, one "caller-file caller function parameter" per line."""
import concurrent.futures, os, pathlib, re, subprocess, sys
import clang.cindex as ci
from clang.cindex import CursorKind as K, TypeKind as T

ROOT = pathlib.Path(__file__).resolve().parent.parent
SKIP = ('src/bgfx_glue/', 'src/sdl/', 'src/linux/')
ARGS = ('-m32 -std=gnu2x -fsyntax-only -w -include src/re/prelude.h -Isrc -Isrc/linux/include -D_GNU_SOURCE -DRE_STANDALONE '
        '-DRE_FIXES -DRE_ENHANCEMENTS -DRE_NO_CD -DRE_SDL -DRE_MODERN_RENDERER -mms-bitfields -fno-strict-aliasing').split()
ARGS += ['-isystem', subprocess.check_output(['clang', '-print-resource-dir'], text=True).strip() + '/include']
NOT_LINUX = re.compile(r'src/(dx_glue/(d3d|d3d_draw|d3d_error|d3d_exec|d3d_mode|d3d_texture|ddraw|windowed)|re/testkeys)\.c$')


def pointee(t):
    """Size of the record a pointer type leads to; 0 = says nothing (void*, bytes, plain numbers)."""
    t = t.get_canonical()
    if t.kind in (T.INCOMPLETEARRAY, T.VARIABLEARRAY):
        return 0
    if t.kind == T.CONSTANTARRAY:
        e = t.element_type.get_canonical()
        return max(t.get_size(), 0) if t.element_count > 1 and e.get_size() > 0 else 0
    if t.kind != T.POINTER:
        return 0
    p = t.get_pointee().get_canonical()
    return max(p.get_size(), 0) if p.kind in (T.RECORD, T.CONSTANTARRAY) else 0


def registers(c):
    """The registers in which a function gets parameters."""
    cc = re.search(r'\b(fastcall|thiscall)\b', c.type.spelling)
    small = [a for a in c.get_arguments() if a.type.get_canonical().kind not in (T.FLOAT, T.DOUBLE, T.LONGDOUBLE, T.RECORD)]
    return 0 if not cc else min(len(small), 2 if cc[1] == 'fastcall' else 1)


def strip(e):
    while e.kind in (K.UNEXPOSED_EXPR, K.PAREN_EXPR, K.CSTYLE_CAST_EXPR):
        kids = [c for c in e.get_children() if c.kind.is_expression()]
        if not kids:
            break
        e = kids[-1]
    return e


def is_address(e):
    """&x, told by the types: the operator gives a pointer to its operand (macros leave no tokens to look at)."""
    t, kid = e.type.get_canonical(), next(e.get_children(), None)
    return kid is not None and t.kind == T.POINTER and t.get_pointee().get_canonical() == kid.type.get_canonical()


def room(e):
    """Bytes from the address e to the end of the variable it lies in, None if e is no address of a variable."""
    e = strip(e)
    if e.kind == K.UNARY_OPERATOR and is_address(e):
        e = strip(next(e.get_children()))
        size = e.type.get_canonical().get_size()
    elif e.type.get_canonical().kind == T.CONSTANTARRAY:
        size = e.type.get_canonical().get_size()
    else:
        return None
    if e.kind == K.MEMBER_REF_EXPR:         # a member: the rest of its record can be meant
        ref, base = e.referenced, next(e.get_children(), None)
        if base is None or ref is None:
            return None
        base = strip(base)
        if base.type.get_canonical().kind == T.POINTER or base.kind != K.DECL_REF_EXPR:
            return None
        off = ref.semantic_parent.type.get_offset(ref.spelling)
        return base.type.get_canonical().get_size() - max(off, 0) // 8
    if e.kind == K.ARRAY_SUBSCRIPT_EXPR:
        base = strip(next(e.get_children()))
        t = base.type.get_canonical()
        return t.get_size() if t.kind == T.CONSTANTARRAY else None
    if e.kind != K.DECL_REF_EXPR or e.referenced is None or e.referenced.kind != K.VAR_DECL:
        return None
    return size


def scan(path):
    rel = str(path.relative_to(ROOT))
    text = path.read_text()
    hooks = {m[2]: int(m[1], 16) for m in re.finditer(r'^RE_HOOK\((0x\w+), (\w+)\)', text, re.M)}
    # clang does not know the %cc of RE_HOOK, which only matters to the linker
    hook = (ROOT / 'src/re/hook.h').read_text()
    hook = re.sub(r'(#define RE_HOOK\(addr, fn\)) __asm__.*', r'\1', hook)
    tu = ci.Index.create().parse(str(path), ARGS, unsaved_files=[('src/re/hook.h', hook), ('./src/re/hook.h', hook), (str(ROOT / 'src/re/hook.h'), hook)])
    errors = [str(d) for d in tu.diagnostics if d.severity >= ci.Diagnostic.Error]
    defs, decls, calls = [], [], []

    def params(c):
        return [(a.spelling, pointee(a.type), a.type.spelling) for a in c.get_arguments()]

    def walk(c, fn):
        for k in c.get_children():
            if c.kind == K.TRANSLATION_UNIT and k.location.file is None:
                continue
            inner = fn
            if k.kind == K.FUNCTION_DECL:
                asm = next((a.spelling for a in k.get_children() if a.kind == K.ASM_LABEL_ATTR), '')
                m = re.search(r're_fn_0x(\w+)', asm)
                if m:
                    decls.append((k.spelling, int(m[1], 16), registers(k), rel, k.location.line))
                if k.is_definition():
                    inner = k.spelling
                    if str(k.location.file) == str(path):
                        defs.append((k.spelling, hooks.get(k.spelling), params(k), rel, k.location.line, registers(k)))
            elif k.kind == K.CALL_EXPR and k.referenced is not None and k.referenced.kind == K.FUNCTION_DECL:
                calls.append((k.referenced.spelling, inner, [room(a) for a in k.get_arguments()], rel, k.location.line))
            walk(k, inner)

    walk(tu.cursor, None)
    return rel, errors, defs, decls, calls


def main():
    os.chdir(ROOT)
    files = [p for p in sorted((ROOT / 'src').rglob('*.c')) if not str(p.relative_to(ROOT)).startswith(SKIP)
             and not NOT_LINUX.search(str(p))]
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 3)) as pool:
        results = list(pool.map(scan, files, chunksize=4))
    okfile = ROOT / 'tests/check_records.ok'
    allowed = {l.split('#')[0].strip() for l in okfile.read_text().splitlines()} if okfile.exists() else set()
    by_addr, by_name, bad, checked, failed = {}, {}, set(), 0, 0
    for rel, errors, defs, _, _ in results:
        if errors:
            failed += 1
            print(f'{rel}: not parsed: {errors[0]}')
        for d in defs:
            by_name[d[0]] = by_name[rel, d[0]] = d
            if d[1]:
                by_addr[d[1]] = d
    for rel, _, _, decls, calls in results:
        local = {n: a for n, a, _, _, _ in decls}
        for name, addr, ps, _, line in decls:
            d = by_addr.get(addr)
            if d and ps < d[5]:         # the stack is tools/audit_calls.py's
                bad.add((rel, line, f'{name}: declared with {ps} parameters in registers, defined with {d[5]} ({d[3]}:{d[4]})', f'{rel} - {name} registers'))
        for name, fn, rooms, _, line in calls:
            d = by_addr.get(local.get(name)) or by_name.get((rel, name)) or by_name.get(name)
            if not d:
                continue
            for (pname, need, _), have in zip(d[2], rooms):
                if have is None or need == 0:
                    continue
                checked += 1
                if have < need:
                    bad.add((rel, line, f'{fn} hands {name} {have:#x} bytes for "{pname}", which is {need:#x} ({d[3]}:{d[4]})', f'{rel} {fn} {name} {pname}'))
    shown = [b for b in sorted(bad) if b[3] not in allowed]
    for rel, line, msg, key in shown:
        print(f'{rel}:{line}: {msg}' + (f'\n    [{key}]' if '-v' in sys.argv else ''))
    print(f'records: {checked} arguments of {len(files)} files checked, {len(shown)} do not fit, {len(bad) - len(shown)} known')
    return 1 if shown or failed else 0


if __name__ == '__main__':
    sys.exit(main())
