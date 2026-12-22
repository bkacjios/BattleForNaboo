#!/usr/bin/env python3
"""Make Ghidra's type headers from the headers in src/: tools/ghidra_types.py OUTDIR

Ghidra's C parser has no preprocessor. A header takes part when it has the line `// ghidra: NN` (NN = parse order, lower
first); the lines with # directives, _Static_assert, RE_ macros and `extern`/function declarations bound with RE_FUNC are
dropped. Everything between `// ghidra: off` and `// ghidra: on` is left out."""
import glob, os, re, sys
src = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src')
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
for p in glob.glob(src + '/**/*.h', recursive=True):
    text = open(p, encoding='utf-8').read()
    m = re.search(r'^// ghidra: (\d+)\s*$', text, re.M)
    if not m:
        continue
    text = re.sub(r'^// ghidra: off.*?^// ghidra: on\s*?$', '', text, flags=re.M | re.S)
    text = re.sub(r'^\s*#(?:[^\n\\]|\\.|\\\n)*$', '', text, flags=re.M)
    text = re.sub(r'^\s*(_Static_assert|static_assert|RE_FUNC|RE_HOOK)\s*\(.*?;\s*$', '', text, flags=re.M | re.S)
    name = os.path.relpath(p, src).replace('/', '_')
    open(os.path.join(out, '%s_%s' % (m.group(1).zfill(2), name)), 'w', encoding='utf-8').write(text)
