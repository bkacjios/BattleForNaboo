#!/usr/bin/env python3
"""Finds functions whose declarations do not fit together in a 64-bit build: tools/audit_abi.py [BUILD_DIR]

In 32 bits a float handed over as a u32 is the same word on the stack; in 64 bits it is in another register. Compares every
RE_FUNC and every plain declaration with the function that RE_HOOK registers: number, kind and size of the parameters, the
result. Integers of 4 bytes and pointers count as the same: the compiler plugin (tools/ptr32) completes them."""
import concurrent.futures, json, re, shlex, sys
import clang.cindex as ci
from clang.cindex import CursorKind as K, TypeKind as T

BUILD = sys.argv[1] if len(sys.argv) > 1 else 'build-linux64'


def kind(t):
    t = t.get_canonical()
    if t.kind == T.VOID:
        return 'v'
    if t.kind == T.FLOAT:
        return 'f'
    if t.kind in (T.DOUBLE, T.LONGDOUBLE):
        return 'd'
    if t.kind in (T.RECORD, T.VECTOR):
        return 's%d' % t.get_size()
    if t.kind in (T.POINTER, T.CONSTANTARRAY, T.INCOMPLETEARRAY, T.FUNCTIONPROTO):
        return 'i'
    return 'i' if t.get_size() <= 4 else 'i8'


def shape(t):
    t = t.get_canonical()
    if t.kind == T.POINTER:
        t = t.get_pointee().get_canonical()
    if t.kind != T.FUNCTIONPROTO:
        return kind(t.get_result()) + '(?)' if t.kind == T.FUNCTIONNOPROTO else None
    return kind(t.get_result()) + '(' + ' '.join(kind(a) for a in t.argument_types()) + (' ...' if t.is_function_variadic() else '') + ')'


def fits(use, real):
    # a result that is not looked at does no harm; one integer more or less moves all others to other registers
    r, a = use[:-1].split('(')
    q, b = real[:-1].split('(')
    return (r == q or r == 'v' or (q == 'v' and r == 'i')) and (a == b or a == '?')


def scan(c):
    args = shlex.split(c['command'])[1:]
    args = [a for a in args if not a.startswith('-fpass-plugin') and a not in ('-c',)]
    i = args.index('-o'); del args[i:i + 2]
    args = [a for a in args if a != c['file']] + ['-Wno-everything']
    tu = ci.Index.create().parse(c['file'], args, options=0)
    out = []

    def walk(n):
        for k in n.get_children():
            if k.kind == K.FUNCTION_DECL:
                m = re.search(r're_fn_(0x[0-9A-Fa-f]{8})', k.mangled_name + ' ' + k.spelling)
                where = '%s:%d' % (k.location.file, k.location.line)
                if m and k.spelling.startswith('re_fn_'):
                    out.append(('def', m[1], '', shape(k.type), where))
                elif m:
                    out.append(('use', m[1], k.spelling, shape(k.type), where))
                elif not k.location.is_in_system_header and '/src/' in where and k.linkage == ci.LinkageKind.EXTERNAL:
                    out.append(('name-def' if k.is_definition() else 'name', k.spelling, k.spelling, shape(k.type), where))
                walk(k)
            elif k.kind.is_statement() or k.kind in (K.COMPOUND_STMT, K.LINKAGE_SPEC):
                walk(k)
    walk(tu.cursor)
    return out


def main():
    db = [c for c in json.load(open(BUILD + '/compile_commands.json')) if '/src/' in c['file'] and 'third_party' not in c['file'] and c['file'].endswith('.c')]
    with concurrent.futures.ProcessPoolExecutor(4) as e:
        found = {x for r in e.map(scan, db, chunksize=8) for x in r}
    jumps = dict(re.findall(r'^re_fn_(0x\w+): jmp re_fn_(0x\w+)', open(BUILD + '/re_image.S').read(), re.M))
    real = {k: (s, w) for t, k, _, s, w in found if t in ('def', 'name-def')}
    bad = 0
    for t, k, name, s, w in sorted(found, key=lambda x: x[4]):
        d = real.get(jumps.get(k, k))
        if t in ('use', 'name') and d and not fits(s, d[0]):
            print('%s: %s %s, but %s has %s' % (w.split('/src/')[-1], name, s, d[1].split('/src/')[-1], d[0]))
            bad += 1
    print('%d declarations of %d functions, %d do not fit' % (sum(x[0] in ('use', 'name') for x in found), len(real), bad))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
