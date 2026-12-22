#!/usr/bin/env python3
"""Make the game load bfn_re.dll at startup by adding an import to the EXE.

    tools/patch_exe.py [original.exe] [patched.exe]
    (defaults: work/game/data_pc/bfn.exe -> bfn_re.exe beside it)

Method: append a new section ".reimp" (readable + writable) that holds a copy
of the import directory with one extra descriptor for bfn_re.dll, importing
its export RE_Attach by name. The PE import data-directory entry is pointed at
the new table. Nothing else in the EXE changes: the old descriptors, thunks
and IAT stay where they are, so all code addresses are identical to the
original. The Windows/Wine loader then maps bfn_re.dll before the EXE entry
point runs, and bfn_re's DllMain installs the hooks.

The original EXE is not changed. Requires: python3 -m pip install pefile.
"""
import os
import struct
import sys

import pefile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
DLL_NAME = b"bfn_re.dll"
IMPORT_NAME = b"RE_Attach"
EXPECTED_TIMESTAMP = 0x3A8347FB  # BFN.exe, PC 1.0


def align(x, a):
    return (x + a - 1) // a * a


def patch(src, dst):
    pe = pefile.PE(src)
    if pe.FILE_HEADER.TimeDateStamp != EXPECTED_TIMESTAMP:
        sys.exit("unexpected EXE (timestamp %#x)" % pe.FILE_HEADER.TimeDateStamp)
    for imp in pe.DIRECTORY_ENTRY_IMPORT:
        if imp.dll.lower() == DLL_NAME:
            sys.exit("%s already imports %s" % (src, DLL_NAME.decode()))

    opt = pe.OPTIONAL_HEADER
    salign, falign = opt.SectionAlignment, opt.FileAlignment
    last = pe.sections[-1]
    sec_rva = align(last.VirtualAddress + max(last.Misc_VirtualSize, last.SizeOfRawData), salign)
    data = bytearray(pe.__data__)
    sec_raw = align(len(data), falign)

    # Room for one more section header before the first section's raw data?
    hdr_end = (pe.DOS_HEADER.e_lfanew + 4 + 20 + pe.FILE_HEADER.SizeOfOptionalHeader
               + 40 * pe.FILE_HEADER.NumberOfSections)
    if hdr_end + 40 > min(s.PointerToRawData for s in pe.sections):
        sys.exit("no room for another section header")

    # Old descriptors (20 bytes each), copied verbatim.
    imp_dir = opt.DATA_DIRECTORY[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]]
    old = []
    off = pe.get_offset_from_rva(imp_dir.VirtualAddress)
    while True:
        d = bytes(data[off:off + 20])
        if d == b"\0" * 20:
            break
        old.append(d)
        off += 20

    # Layout of the new section.
    n_desc = len(old) + 2                      # old + ours + terminator
    desc_off = 0
    ilt_off = align(desc_off + 20 * n_desc, 8)
    iat_off = ilt_off + 8
    hint_off = iat_off + 8
    name_off = align(hint_off + 2 + len(IMPORT_NAME) + 1, 2)
    size = name_off + len(DLL_NAME) + 1

    sec = bytearray(size)
    for i, d in enumerate(old):
        sec[20 * i:20 * i + 20] = d
    # IMAGE_IMPORT_DESCRIPTOR: OriginalFirstThunk, TimeDateStamp, ForwarderChain, Name, FirstThunk
    struct.pack_into("<IIIII", sec, 20 * len(old),
                     sec_rva + ilt_off, 0, 0, sec_rva + name_off, sec_rva + iat_off)
    struct.pack_into("<II", sec, ilt_off, sec_rva + hint_off, 0)   # by name
    struct.pack_into("<II", sec, iat_off, sec_rva + hint_off, 0)
    struct.pack_into("<H", sec, hint_off, 1)
    sec[hint_off + 2:hint_off + 2 + len(IMPORT_NAME)] = IMPORT_NAME
    sec[name_off:name_off + len(DLL_NAME)] = DLL_NAME

    raw_size = align(size, falign)
    data += b"\0" * (sec_raw - len(data))
    data += bytes(sec) + b"\0" * (raw_size - size)

    # Section header.
    hdr = struct.pack("<8sIIIIIIHHI", b".reimp", size, sec_rva, raw_size, sec_raw,
                      0, 0, 0, 0, 0xC0000040)  # initialized data, read, write
    data[hdr_end:hdr_end + 40] = hdr

    # Patch headers in the raw bytes via a fresh pefile view.
    out = pefile.PE(data=bytes(data))
    out.FILE_HEADER.NumberOfSections += 1
    out.OPTIONAL_HEADER.SizeOfImage = align(sec_rva + size, salign)
    out.OPTIONAL_HEADER.SizeOfInitializedData += raw_size
    d = out.OPTIONAL_HEADER.DATA_DIRECTORY[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]]
    d.VirtualAddress = sec_rva + desc_off
    d.Size = 20 * n_desc
    out.OPTIONAL_HEADER.CheckSum = 0
    out.OPTIONAL_HEADER.CheckSum = out.generate_checksum()
    out.write(dst)

    # Verify.
    chk = pefile.PE(dst)
    dlls = [e.dll.decode() for e in chk.DIRECTORY_ENTRY_IMPORT]
    assert dlls[-1].lower() == DLL_NAME.decode() and len(dlls) == len(old) + 1, dlls
    print("patched %s -> %s\n  imports: %s" % (src, dst, ", ".join(dlls)))


if __name__ == "__main__":
    game = os.path.join(ROOT, "work", "game", "data_pc")
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(game, "bfn.exe")
    dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(game, "bfn_re.exe")
    patch(src, dst)
