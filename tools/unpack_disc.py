#!/usr/bin/env python3
"""Lay out the working folders from the disc image.

    tools/unpack_disc.py "Star Wars - Battle for Naboo (USA).zip" [ROOT]

ROOT defaults to the parent of the repository. Creates:
    originals/disc/                  the .bin/.cue from the zip
    originals/battle_for_naboo.iso   the same disc with 2048-byte sectors
    work/cd/                         the files on the disc, read-only
    work/game/                       the game as the installer lays it out (the file list of setup.ini)
    work/bin/                        the binaries to analyze, read-only
Needs 7z. Refuses to run if work/ or originals/ has any of these already.
"""
import configparser, fnmatch, os, shutil, stat, subprocess, sys, zipfile
from pathlib import Path

RAW = 2352


def bin_to_iso(src, dst):
    with open(src, 'rb') as f, open(dst, 'wb') as o:
        n = 0
        while b := f.read(RAW):
            if len(b) != RAW or b[:12] != b'\0' + b'\xff' * 10 + b'\0' or b[15] not in (1, 2):
                sys.exit('%s: bad sector %d' % (src, n))
            o.write(b[16:2064] if b[15] == 1 else b[24:2072])
            n += 1
    return n


def find(d, pattern):
    """Files in d matching pattern, ignoring case as Windows does."""
    return sorted(p for p in d.iterdir() if p.is_file() and fnmatch.fnmatch(p.name.lower(), pattern.lower()))


def install(cd, game):
    ini = configparser.ConfigParser(strict=False, interpolation=None)
    ini.read_string(find(cd / 'Install', 'setup.ini')[0].read_text('latin1'))
    sec = {k: v.strip().strip('"').replace('\\', '/') for k, v in ini['Installation'].items()}
    i = 1
    while 'file%d' % i in sec:
        files = find(cd / sec['source%d' % i], sec['file%d' % i])
        if not files:
            sys.exit('not on the disc: %s/%s' % (sec['source%d' % i], sec['file%d' % i]))
        target = game / sec['target%d' % i]
        target.mkdir(parents=True, exist_ok=True)
        for p in files:
            shutil.copy2(p, target / p.name)
            (target / p.name).chmod(0o644)
        i += 1
    for k, v in sec.items():
        if k.startswith('emptyfolder') and v:
            (game / v).mkdir(parents=True, exist_ok=True)


def read_only(d):
    for p in [*d.rglob('*'), d]:
        p.chmod(p.stat().st_mode & ~(stat.S_IWUSR | stat.S_IWGRP | stat.S_IWOTH))


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    root = Path(sys.argv[2]) if len(sys.argv) == 3 else Path(__file__).resolve().parents[2]
    disc, iso = root / 'originals/disc', root / 'originals/battle_for_naboo.iso'
    cd, game, bins = root / 'work/cd', root / 'work/game', root / 'work/bin'
    for p in (disc, iso, cd, game, bins):
        if p.exists():
            sys.exit('%s exists already' % p)
    disc.mkdir(parents=True)
    with zipfile.ZipFile(sys.argv[1]) as z:
        z.extractall(disc)
    images = list(disc.glob('*.bin'))
    if len(images) != 1:
        sys.exit('expected one .bin in the zip')
    print('%d sectors' % bin_to_iso(images[0], iso))
    subprocess.run(['7z', 'x', '-y', '-o' + str(cd), str(iso)], check=True, stdout=subprocess.DEVNULL)
    install(cd, game)
    bins.mkdir()
    for src, name in (('Install/bfn.exe', 'bfn_game.exe'), ('BattleforNaboo.exe', 'bfn_launcher.exe'),
                      ('Install/LecSetup.dll', 'LecSetup.dll')):
        shutil.copy2(cd / src, bins / name)
        (bins / name).chmod(0o444)
    read_only(cd)
    print('ready: %s' % game)


if __name__ == '__main__':
    main()
