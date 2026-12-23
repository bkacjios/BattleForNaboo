#!/usr/bin/env python3
"""Reads the table of tests/compare (compare's output) and fails for every difference that known.txt does not explain.

known.txt has a function, what differs (without the values) and the reason on a line. Another difference in the same
function counts as new. `--accept REASON` adds what is new, once you have looked at it."""
import re
import sys
from pathlib import Path

KNOWN = Path(__file__).parent / 'known.txt'


def key(why):
    head = re.sub(r', \+0x\w+$|, \+0$', '', why.split(': ')[0])
    return re.sub(r'0x[0-9a-f]+|(?<= )-?\d+(?=[ ,)]|$)', '#', head) if not head.startswith('call ') else re.sub(r'^call \d+', 'call', head)


def main():
    rows = [l.rstrip('\n').split('\t') for l in open(sys.argv[1])]
    known = {}
    for l in KNOWN.read_text().splitlines() if KNOWN.exists() else ():
        if l and l[0] != '#':
            name, what, reason = l.split('\t')
            known[name, re.sub(r'(?<=record )\d+', '#', what)] = reason
    differ = [r for r in rows if int(r[3])]
    nothing = [r for r in rows if not int(r[3]) and not int(r[2])]
    new = [r for r in differ if (r[1], key(r[8])) not in known]
    if len(sys.argv) > 3 and sys.argv[2] == '--accept':
        with open(KNOWN, 'a') as f:
            for r in new:
                f.write(f'{r[1]}\t{key(r[8])}\t{sys.argv[3]}\n')
        print(f'{len(new)} added')
        return 0
    for r in new:
        print(f'NEW: {r[1]} ({r[9]}), seed {r[7]}: {r[8]}')
    print(f'{len(rows)} functions: {len(rows) - len(differ) - len(nothing)} do the same as the original, '
          f'{len(differ) - len(new)} differ in a known way, {len(nothing)} could not be compared, {len(new)} differ. '
          f'{sum(int(r[5]) for r in rows)} of {sum(int(r[6]) for r in rows)} blocks of code run.')
    return 1 if new else 0


sys.exit(main())
