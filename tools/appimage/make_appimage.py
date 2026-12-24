#!/usr/bin/env python3
"""Packs the native Linux build as an AppImage (cmake -DRE_APPIMAGE=ON). Needs mksquashfs, objdump, strip and pefile.
usage: make_appimage.py PROGRAM LAUNCHER_EXE GAME_DIR RUNTIME OUT
LAUNCHER_EXE: the original's BattleforNaboo.exe, for its icon (bfn.exe has none)
GAME_DIR: the folder with data.hdr and data.bin, to pack them too; "" leaves them out.
The program holds data of the original in any case: never publish an AppImage."""
import os, re, shutil, subprocess, sys
from pathlib import Path

import pefile

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import exe_icon

OLDEST_GLIBC = (2, 39)       # SteamOS 3.6
DATA = 'data.hdr', 'data.bin'
NAME = 'battle_for_naboo_re'
DESKTOP = """[Desktop Entry]
Type=Application
Name=Star Wars: Battle for Naboo
Exec=%s
Icon=%s
Categories=Game;
""" % (NAME, NAME)


def check_glibc(f):
    need = subprocess.run(['objdump', '-p', f], check=True, capture_output=True, text=True).stdout
    bad = {v for v in re.findall(r'\bGLIBC_(\S+)', need)
           if not re.fullmatch(r'[\d.]+', v) or tuple(map(int, v.split('.'))) > OLDEST_GLIBC}
    if bad:
        sys.exit('%s needs GLIBC_%s: too new for glibc %d.%d (see src/linux/old_glibc.c)' % (f, ', '.join(sorted(bad)), *OLDEST_GLIBC))


def main():
    program, exe, game, runtime, out = sys.argv[1:]
    app = Path(out).with_suffix('.AppDir')
    shutil.rmtree(app, ignore_errors=True)
    app.mkdir()
    subprocess.run(['strip', '-o', app / NAME, program], check=True)
    check_glibc(app / NAME)
    shutil.copy(Path(__file__).with_name('AppRun'), app / 'AppRun')
    (app / (NAME + '.desktop')).write_text(DESKTOP)
    pixels = exe_icon.rgba(pefile.PE(exe))
    (app / (NAME + '.png')).write_bytes(exe_icon.png(*pixels, scale=256 // pixels[0]))
    (app / '.DirIcon').symlink_to(NAME + '.png')
    if game:
        (app / 'game').mkdir()
        for n in DATA:
            src = next((f for f in Path(game).iterdir() if f.name.lower() == n), None)
            if not src: sys.exit('no %s in %s (RE_APPIMAGE_GAME_DIR)' % (n, game))
            shutil.copyfile(src, app / 'game' / n)
    squash = Path(out).with_suffix('.squashfs')
    subprocess.run(['mksquashfs', app, squash, '-root-owned', '-noappend', '-comp', 'zstd', '-quiet', '-no-progress'], check=True)
    with open(out, 'wb') as f:
        f.write(Path(runtime).read_bytes())
        f.write(squash.read_bytes())
    os.chmod(out, 0o755)
    squash.unlink()
    shutil.rmtree(app)
    print('%s: %.0f MB%s' % (out, os.path.getsize(out) / 1e6, ', with the game\'s data: do not publish it' if game else ''))


main()
