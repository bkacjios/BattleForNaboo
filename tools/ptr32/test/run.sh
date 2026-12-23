#!/bin/sh
# Builds the plugin and its tests, and runs them: tools/ptr32/test/run.sh [work folder]
set -e
cd "$(dirname "$0")"
out=${1:-$(mktemp -d)}
clang++ -shared -fPIC -O1 $(llvm-config --cxxflags) -std=c++20 -w ../ptr32.cpp -o "$out/ptr32.so"
for o in -O0 -O2; do
    clang -fms-extensions -w $o -fPIE -pie -fuse-ld=lld -Wl,-no-pie,--image-base=0x100400000 \
        -fpass-plugin="$out/ptr32.so" t.c v.c w.c u.c -o "$out/t"
    "$out/t"
done
