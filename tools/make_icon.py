#!/usr/bin/env python3
"""The icon of the original's launcher (BattleforNaboo.exe; bfn.exe has none) for the standalone builds.
usage: make_icon.py LAUNCHER_EXE OUT.rc    Windows: OUT.rc, and OUT.ico with all its sizes
       make_icon.py LAUNCHER_EXE OUT.S     Linux: re_icon, 32x32 RGBA, for the window
The files hold data of the original: do not publish them."""
import struct
import sys
from pathlib import Path

import pefile

import exe_icon


def ico(pe):
    """the launcher's first icon as an .ico file"""
    kinds = {t.id: t.directory.entries for t in pe.DIRECTORY_ENTRY_RESOURCE.entries}

    def data(entry):
        d = entry.directory.entries[0].data.struct
        return pe.get_data(d.OffsetToData, d.Size)
    images = {e.id: data(e) for e in kinds[pefile.RESOURCE_TYPE["RT_ICON"]]}
    group = data(kinds[pefile.RESOURCE_TYPE["RT_GROUP_ICON"]][0])
    count = struct.unpack_from("<H", group, 4)[0]
    head, body = group[:6], b""
    for i in range(count):
        entry = group[6 + 14 * i:20 + 14 * i]           # as in the file, but for its last field: a number, not a place
        head += entry[:12] + struct.pack("<I", 6 + 16 * count + len(body))
        body += images[struct.unpack_from("<H", entry, 12)[0]]
    return head + body


def main():
    launcher, out = sys.argv[1], Path(sys.argv[2])
    pe = pefile.PE(launcher)
    if out.suffix == ".rc":
        out.with_suffix(".ico").write_bytes(ico(pe))
        out.write_text('1 ICON "%s"\n' % out.with_suffix(".ico").as_posix())
        return
    w, h, pixels = exe_icon.rgba(pe)
    assert (w, h) == (32, 32)
    out.write_text('.section .rodata\n.globl re_icon\nre_icon:\n.byte %s\n.section .note.GNU-stack, "", %%progbits\n'
                   % ", ".join(map(str, pixels)))


main()
