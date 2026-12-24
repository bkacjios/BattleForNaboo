#!/usr/bin/env python3
"""Make the standalone build's data object from an original BFN.EXE.

    tools/make_image.py ORIGINAL.exe SRC_DIR OUT.S [elf|elf64|pe64]

OUT.S defines `re_image` (src/re/hook.h): the original .rdata, .data, the zeroed variables behind it and the import
slots, in one piece, as long as they are not C variables yet (RE_VAR_DEF, RE_VAR_DATA: nothing may use those here).
Every pointer in it (found through the original's relocation table) is written as a symbol, so the
linker can put it anywhere:

    to data        re_image + offset
    to a function  re_fn_0xADDR, our function (RE_HOOK)
    to the original C library's internals  0xC0000000 + address: nothing uses them; following one is an access violation

It also defines re_fn_0xADDR for each used entry of the EXE's jump table (0x401005 and up) as a jump to our function.
With "elf" the object is for the native Linux build: plain symbol names. "elf64" is the same for RE_64: each
pointer is the distance from re_image, in 32 bits (RE_IMAGE_PTR). "pe64" is that for 64-bit Windows. The bytes are in OUT.bin next to OUT.S; both hold copyrighted game data: do not publish them.
Requires: python3 -m pip install pefile.
"""
import glob
import os
import re
import struct
import sys

import pefile

TIMESTAMP = 0x3A8347FB   # PC 1.0
BASE, START, IDATA, END = 0x400000, 0x51A000, 0x62B000, 0x62C400
# import slots read by address: the symbol of each function
IMPORTS = {
    "timeGetTime": "_timeGetTime@0", "timeSetEvent": "_timeSetEvent@20", "timeKillEvent": "_timeKillEvent@4",
    "timeBeginPeriod": "_timeBeginPeriod@4", "timeEndPeriod": "_timeEndPeriod@4",
}


def main():
    elf = sys.argv[4:] in (["elf"], ["elf64"])
    pe64 = sys.argv[4:] == ["pe64"]
    plain = elf or pe64                         # C names have no underscore in front
    base = "-re_image" if pe64 or sys.argv[4:] == ["elf64"] else ""
    if len(sys.argv) != (5 if plain else 4):
        sys.exit(__doc__)
    original, src, out = sys.argv[1:4]
    if not os.path.exists(original):
        sys.exit("%s not found: give the path of your BFN.EXE (-DRE_ORIGINAL_EXE=...)" % original)
    pe = pefile.PE(original)
    if pe.FILE_HEADER.TimeDateStamp != TIMESTAMP or pe.OPTIONAL_HEADER.ImageBase != BASE:
        sys.exit("%s is not the supported BFN.EXE (1.0, timestamp %#x)" % (original, TIMESTAMP))
    functions, used = set(), set()
    moved, uses = [], []                        # C variables of their own (RE_VAR_DEF); addresses the source reads here
    for f in glob.glob(os.path.join(src, "**", "*.[ch]"), recursive=True):
        with open(f, encoding="utf-8", errors="replace") as h:
            text = re.sub(r"//.*", "", h.read())
        functions.update(int(a, 16) for a in re.findall(r"\bRE_(?:HOOK|LIB)\(0x([0-9A-F]{8}),", text))
        used.update(int(a, 16) for a in re.findall(r"\bRE_(?:FUNC|CODE)\(0x([0-9A-F]{8})\b", text))
        wrong = re.search(r"\bRE_(?:ADDR|GLOBAL|ARRAY)\(0x0*4[0-9A-F]{5}\b", text) if not f.endswith("hook.h") else None
        if wrong:
            sys.exit("%s: %s...) is a function: use RE_CODE" % (f, wrong[0]))
        moved += [(int(a, 16), int(a, 16) + int(n, 0), v) for a, n, v in
                  re.findall(r"^RE_VAR_(?:DEF|DATA)\(0x([0-9A-F]{8}), (\w+), .*, (\w+)(?:\);|,$)", text, re.M)]
        # any number that is such an address, however it is written, but for RE_VAR's own lines and RE_IMAGE
        rest = re.sub(r"^RE_VAR(?:_DEF|_DATA)?\([^\n]*|\bRE_IMAGE\(0x\w+|/\*.*?\*/", "", text, flags=re.M | re.S)
        uses += [(int(a, 16), f) for a in re.findall(r"\b0x0*(5[1-9A-Fa-f][0-9A-Fa-f]{4}|6[0-2][0-9A-Fa-f]{4})\b", rest)]
    for start, end, name in moved:
        for a, f in uses:
            if start <= a < end:
                sys.exit("%s uses %#x, which is part of the variable %s (RE_VAR_DEF)" % (f, a, name))

    image = bytearray(pe.get_memory_mapped_image())
    word = lambda at: struct.unpack_from("<I", image, at - BASE)[0]

    def target(at):                             # follows an entry of the jump table
        return (at + 5 + word(at + 1)) & 0xffffffff if image[at - BASE] == 0xE9 else at
    data = next(s for s in pe.sections if s.Name.startswith(b".data"))
    raw_end = BASE + data.VirtualAddress + data.SizeOfRawData
    words = {}                                  # address of a 32 bit word -> what the assembler writes there
    count = {"data": 0, "function": 0, "C library": 0}
    for block in pe.DIRECTORY_ENTRY_BASERELOC:
        for e in block.entries:
            at = BASE + e.rva
            if e.type != pefile.RELOCATION_TYPE["IMAGE_REL_BASED_HIGHLOW"] or at < START:
                continue
            if not at < raw_end:
                sys.exit("relocation at %#x outside the data" % at)
            to = word(at)
            if START <= to <= END:
                words[at] = "re_image+%#x%s" % (to - START, base)
                for start, end, name in moved:
                    if start <= to < end:       # a table of the original's leads to a C variable
                        if any(a <= at < b for a, b, _ in moved):   # a link inside the variables' old places: dead data
                            break
                        if to != start:
                            sys.exit("pointer at %#x to %#x, inside the variable %s (RE_VAR_DEF)" % (at, to, name))
                        words[at] = ("" if plain else "_") + name + base
                count["data"] += 1
            elif to in functions or target(to) in functions:
                words[at] = "re_fn_0x%08X%s" % (to, base)
                used.add(to)
                count["function"] += 1
            elif BASE + 0x1000 <= to < START:
                words[at] = "%#x" % (0xC0000000 + to)
                count["C library"] += 1
            else:
                sys.exit("pointer at %#x to %#x: not data, not code" % (at, to))
    slots, seen = {}, set()
    for dll in pe.DIRECTORY_ENTRY_IMPORT:
        for i in dll.imports:
            name = (i.name or b"").decode()
            if name in IMPORTS:
                slots[i.address] = IMPORTS[name][1:].split("@")[0] if plain else IMPORTS[name]
                seen.add(name)
    if set(IMPORTS) - seen:
        sys.exit("no import of %s" % ", ".join(sorted(set(IMPORTS) - seen)))

    binary = os.path.splitext(out)[0] + ".bin"
    with open(binary, "wb") as f:
        f.write(image[START - BASE:raw_end - BASE])
    lines = ["# Made by tools/make_image.py from an original EXE: copyrighted game data, do not publish.",
             '.section .data.reimage, "aw", %progbits' if elf else '.section .reimage, "dw"', ".balign 4096", ".globl re_image", "re_image:"]
    pos = START
    for at in sorted(words):
        if at > pos:
            lines.append('.incbin "%s", %d, %d' % (binary, pos - START, at - pos))
        elif at < pos:
            sys.exit("overlapping pointers at %#x" % at)
        lines.append(".long " + words[at])
        pos = at + 4
    lines.append('.incbin "%s", %d, %d' % (binary, pos - START, raw_end - pos))
    pos = raw_end
    for at in sorted(slots):
        lines += [".skip %d" % (at - pos), ".long " + ("0" if base else slots[at])]
        pos = at + 4
    lines += [".skip %d" % (END - pos)]
    if elf:                                     # where moved variables were: nothing may write there (src/linux/testkeys.c)
        lines += [".section .rodata", ".balign 4", ".globl re_moved", "re_moved:"]
        lines += [".long %#x, %d" % (a - START, b - a) for a, b, _ in sorted(set(moved))] + [".long 0, 0"]
    lines += [".text"]
    jumps = 0
    for at in sorted(used - functions):
        if target(at) not in functions:
            sys.exit("the source uses the function at %#x, which nothing defines" % at)
        lines += [".globl re_fn_0x%08X" % at, "re_fn_0x%08X: jmp re_fn_0x%08X" % (at, target(at))]
        jumps += 1
    if elf:
        lines.append('.section .note.GNU-stack, "", %progbits')
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("%s: %d bytes of original data, %s, %d jumps" % (
        out, END - START, ", ".join("%d %s pointers" % (n, k) for k, n in count.items()), jumps))


main()
