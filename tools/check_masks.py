#!/usr/bin/env python3
"""Partial-register mask selects (tools/partial_masks.py) inside the functions hooked in the given C files,
each matched against the C body of its hook. Used by tools/check.sh.

    tools/check_masks.py [--src-root DIR] FILE.c...

One line per hit:
    ok     sbb-address fn: -1 -> V   file:line: C line that holds V (or the 0-case value)
    WRONG  ...  the C holds the wrong reading (imm + k), not the -1 value
    CHECK  ...  no matching constant found in the C body: compare by hand (tools/fn.py ADDR)
Exit status: 1 if any WRONG.
"""
import os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fn  # noqa: E402
from partial_masks import scan, signed  # noqa: E402


def patterns(v):
    """Regexes matching the 32-bit value v written in C (hex, decimal, negative, 16-bit hex)."""
    if v < 0x80000000:
        return [r'\b0x0*%x\b' % v, r'(?<![\w.])%d\b(?!\.)' % v]
    n = (1 << 32) - v
    return [r'-\s*0x0*%x\b' % n, r'-\s*%d\b(?!\.)' % n, r'\b0x0*%x\b' % v, r'\b0x0*%x\b' % (v & 0xffff)]


def strip_comments(line):
    line = re.sub(r'/\*.*?\*/', '', line)
    return line.split('//', 1)[0]


def find(body, first_line, v):
    if v < 2 or v > 0xfffffffe:          # 0, 1, -1: too common to match
        return None
    for i, l in enumerate(body.split('\n')):
        code = strip_comments(l)
        if any(re.search(p, code, re.I) for p in patterns(v)):
            return first_line + i, l.strip()
    return None


def main():
    args = sys.argv[1:]
    root = None
    if args[:1] == ['--src-root']:
        root, args = args[1], args[2:]
    S = fn.Syms()
    bad = 0
    for path in args:
        if not path.endswith('.c') or not os.path.exists(path):
            continue
        txt = open(path, encoding='utf-8', errors='replace').read()
        shown = os.path.relpath(path, root) if root else path
        for m in re.finditer(r'RE_HOOK\(\s*(0x[0-9A-Fa-f]+)\s*,\s*(\w+)\s*\)', txt):
            a, name = int(m.group(1), 16), m.group(2)
            size = S.size.get(a) or ((S.next_func(a) or a + 16) - a)
            hits = scan('%#x' % a, '%#x' % (a + size))
            if not hits:
                continue
            body = fn.c_body(txt, name)
            for addr, k, m1, wrong in hits:
                where = None
                if body:
                    where = find(body[1], body[0], m1) or (find(body[1], body[0], k) if m1 < 2 or m1 > 0xfffffffe else None)
                    w = find(body[1], body[0], wrong)
                    if w and not where:
                        bad += 1
                        print('WRONG %08x %s: -1 -> %s, C has the wrong reading %s  %s:%d: %s'
                              % (addr, name, signed(m1), signed(wrong), shown, w[0], w[1][:70]))
                        continue
                vals = '0 -> %s, -1 -> %s' % (signed(k), signed(m1))
                if where:
                    print('ok    %08x %s: %s  %s:%d: %s' % (addr, name, vals, shown, where[0], where[1][:70]))
                else:
                    print('CHECK %08x %s: %s (not %s)' % (addr, name, vals, signed(wrong)))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
