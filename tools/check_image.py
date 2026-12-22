#!/usr/bin/env python3
"""Check a standalone EXE: is the original data in it right, and does anything still use an original address?

    tools/check_image.py LINKED.exe ORIGINAL.exe [--nm NM] [--objdump OBJDUMP]

LINKED.exe is bfn_re.exe (with symbols) of a build with -DRE_IMAGE_BASE=0x10000000: there, a number between 0x401000
and 0x62C400 in the code or the data cannot be one of our addresses. Exit status 1 if something is wrong.
"""
import argparse
import re
import struct
import subprocess
import sys

import pefile

START, RAW_END, END = 0x51A000, 0x539000, 0x62C400
ap = argparse.ArgumentParser()
ap.add_argument("linked")
ap.add_argument("original")
ap.add_argument("--nm", default="i686-w64-mingw32-nm")
ap.add_argument("--objdump", default="i686-w64-mingw32-objdump")
a = ap.parse_args()

new, org = pefile.PE(a.linked, fast_load=True), pefile.PE(a.original)
base = new.OPTIONAL_HEADER.ImageBase
if base < 0x10000000:
    sys.exit("%s is at %#x: build with -DRE_IMAGE_BASE=0x10000000" % (a.linked, base))
sym = {}
for line in subprocess.run([a.nm, a.linked], check=True, capture_output=True, text=True).stdout.splitlines():
    m = re.match(r"([0-9a-f]+) \w (.*)", line)     # undefined symbols have no value
    if m:
        sym[m[2]] = int(m[1], 16)
image = sym["re_image"]
ni, oi = new.get_memory_mapped_image(), org.get_memory_mapped_image()
word = lambda m, at, b: struct.unpack_from("<I", m, at - b)[0]
bad = []

# ---- the data: equal, except the pointers, which must name the same thing
special = {}
for block in org.DIRECTORY_ENTRY_BASERELOC:
    for e in block.entries:
        if e.type == 3 and e.rva + 0x400000 >= START:
            special[e.rva + 0x400000] = "pointer"
for dll in org.DIRECTORY_ENTRY_IMPORT:
    for i in dll.imports:
        special[i.address] = "import"
IDATA = 0x62B000        # the import slots, behind the zeroed variables
n = {"data": 0, "function": 0, "C library": 0}
at = START
while at < RAW_END:
    kind = special.get(at)
    if kind is None:
        if ni[image - base + at - START] != oi[at - 0x400000]:
            bad.append("data byte at %#x differs" % at)
        at += 1
        continue
    if kind == "pointer":
        o, w = word(oi, at, 0x400000), word(ni, image + at - START, base)
        if START <= o <= END:
            ok, k = w == image + o - START, "data"
        elif "re_fn_0x%08X" % o in sym:
            ok, k = w == sym["re_fn_0x%08X" % o], "function"
        else:
            ok, k = w == 0xC0000000 + o, "C library"
        n[k] += 1
        if not ok:
            bad.append("%s pointer at %#x: %#x became %#x" % (k, at, o, w))
    at += 4
if any(ni[image - base + RAW_END - START:image - base + IDATA - START]):
    bad.append("the variables behind .data are not zero")

# ---- our code: no operand is an original address. Text and other constants fall into that range too, so only numbers
# that the original itself relocates count as addresses.
known = {word(oi, 0x400000 + e.rva, 0x400000) for b in org.DIRECTORY_ENTRY_BASERELOC for e in b.entries if e.type == 3}
other = 0
fn = ""
dis = subprocess.run([a.objdump, "-d", "-M", "intel", "--no-show-raw-insn", a.linked], check=True, capture_output=True,
                     text=True).stdout
for line in dis.splitlines():
    if line.endswith(">:"):
        fn = line.split("<")[1][:-2]
        continue
    ins = line.split("\t", 1)
    if len(ins) < 2:
        continue
    for x in re.findall(r"0x([0-9a-f]{6})\b", ins[1].split("#")[0]):
        if 0x401000 <= int(x, 16) < 0x62C400:
            if int(x, 16) in known:
                bad.append("code in %s: %s" % (fn, ins[1].strip()))
            else:
                other += 1
# ---- our data: the same for aligned words
for s in new.sections:
    name = s.Name.rstrip(b"\0").decode()
    if name in (".data", ".rdata"):
        d, va = s.get_data(), base + s.VirtualAddress
        for i in range(0, len(d) - 3, 4):
            w = struct.unpack_from("<I", d, i)[0]
            if w in known and not image <= va + i < image + END - START:
                if all(c == 0 or 32 <= c < 127 for c in d[i:i + 4]):
                    print("note: word at %#x in %s: %#x, looks like text: %r" % (va + i, name, w, d[max(0, i - 8):i + 8]))
                else:
                    bad.append("word at %#x in %s: %#x" % (va + i, name, w))

print("%d data, %d function and %d C library pointers checked, %d constants passed over; %d problems" % (
    *n.values(), other, len(bad)))
print("\n".join(bad))
sys.exit(bool(bad))
