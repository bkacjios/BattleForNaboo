#!/usr/bin/env python3
"""The progress table in README.md: how many of the game's functions have a C version (RE_HOOK in src/).

    tools/progress.py            print the table for the files in src/
    tools/progress.py --staged   update README.md in the commit being made (tools/hooks/pre-commit)

tools/progress_functions.tsv lists address and size of every function, without the C runtime library."""
import pathlib, re, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
BEGIN, END = '<!-- progress: written by tools/progress.py -->', '<!-- /progress -->'
AREAS = [
    ('System layer and renderer', [(0x404100, 0x42A000)]),
    ('Audio', [(0x42A000, 0x42B440), (0x4F3FF0, 0x501794)]),
    ('Main loop, objects, models', [(0x42B440, 0x440000)]),
    ('AI and other code, mostly not identified yet', [(0x440000, 0x47C000)]),
    ('World, textures, weapons, explosions', [(0x47C000, 0x4A8000)]),
    ('Menus, speech, cutscenes, medals', [(0x4A8000, 0x4C8000)]),
    ('Effects, HUD, radar, controls', [(0x4C8000, 0x4F3FF0)]),
]


def git(*args, data=None):
    return subprocess.run(['git', *args], cwd=ROOT, input=data, capture_output=True, check=True).stdout


def table(source):
    hooked = {int(a, 16) for a in re.findall(r'^\s*RE_HOOK\(0x([0-9A-Fa-f]{8})', source, re.M)}
    functions = [(int(a, 16), int(s)) for a, s in
                 (line.split() for line in (ROOT / 'tools/progress_functions.tsv').read_text().splitlines())]
    rows, total = [], [0, 0, 0, 0]
    for name, ranges in AREAS:
        mine = [(a, s) for a, s in functions if any(lo <= a < hi for lo, hi in ranges)]
        done = [(a, s) for a, s in mine if a in hooked]
        n = [len(done), len(mine), sum(s for _, s in done), sum(s for _, s in mine)]
        total = [x + y for x, y in zip(total, n)]
        rows.append((name, n))
    out = ['| Area | Done | Total | Left | Share of code size |', '|---|--:|--:|--:|--:|']
    for name, n in rows + [('**Total**', total)]:
        cells = [f'{n[0]:,}', f'{n[1]:,}', f'{n[1] - n[0]:,}', f'{int(1000 * n[2] / n[3]) / 10:.1f}%']
        if name.startswith('**'):
            cells = [f'**{c}**' for c in cells]
        out.append(f'| {name} | ' + ' | '.join(cells) + ' |')
    return '\n'.join(out)


def replace(text, new):
    i, j = text.find(BEGIN), text.find(END)
    return text if i < 0 or j < i else f'{text[:i]}{BEGIN}\n{new}\n{text[j:]}'


def main():
    if '--staged' not in sys.argv:
        print(table('\n'.join(f.read_text() for f in sorted((ROOT / 'src').rglob('*.c')))))
        return
    # Only what is in the commit counts. README.md is changed in the index and, separately, in the working tree, so other
    # edits to it that are not staged stay unstaged.
    source = subprocess.run(['git', 'grep', '--cached', '-h', 'RE_HOOK(0x', '--', 'src/*.c'], cwd=ROOT, capture_output=True,
                            text=True).stdout
    new = table(source)
    old = git('show', ':README.md').decode()
    text = replace(old, new)
    if text != old:
        blob = git('hash-object', '-w', '--stdin', data=text.encode()).decode().strip()
        git('update-index', '--cacheinfo', f'100644,{blob},README.md')
    readme = ROOT / 'README.md'
    if readme.exists():
        old = readme.read_text()
        text = replace(old, new)
        if text != old:
            readme.write_text(text)


if __name__ == '__main__':
    main()
