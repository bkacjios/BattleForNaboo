#!/bin/sh
# Builds the comparison with the original into build-tests/ (32-bit Linux, without the fixes and additions).
set -e
cd "$(dirname "$0")/../.."
B=build-tests; mkdir -p $B/o
export CF="-m32 -march=i686 -mfpmath=387 -fno-pie -fno-stack-protector -mms-bitfields -malign-double -include src/re/prelude.h
  -fno-strict-aliasing -fwrapv -std=gnu2x -O2 -g -w -Isrc -Isrc/linux/include -D_GNU_SOURCE -DRE_COMPARE
  -fno-reorder-blocks-and-partition -fno-ipa-cp -fno-ipa-sra -fno-ipa-icf -fno-partial-inlining"
grep -l 'RE_HOOK(' src/*/*.c | grep -vE '^src/(linux|bgfx_glue|sdl|re)/|dx_glue/(d3d|d3d_draw|d3d_error|d3d_exec|d3d_mode|d3d_texture|ddraw|windowed)\.c|pc/pc_registry\.c' > $B/files
newest=$(ls -t $(git ls-files 'src/*.h') tests/compare/build.sh | head -1)
while read -r f; do o=$B/o/$(echo "$f" | tr / _).o; [ "$o" -nt "$f" ] && [ "$o" -nt "$newest" ] || echo "$f"; done < $B/files > $B/todo
xargs -a $B/todo -P"${JOBS:-4}" -I{} sh -c 'gcc $CF -c {} -o build-tests/o/$(echo {} | tr / _).o'
nm $B/o/*.o | awk '$1=="U"{u[$2]} NF==3{d[$3]} END{for(s in u) if(!(s in d)) print s}' > $B/wanted
python3 tests/compare/describe.py imports $B/imports.S $B/wanted
gcc -m32 -c $B/imports.S -o $B/imports.o
gcc -m32 -O2 -g -std=gnu2x -Wall -Wextra -fno-pie -fcf-protection=none -include src/re/prelude.h -Isrc -D_GNU_SOURCE -c tests/compare/compare.c -o $B/compare.o
# Our code must not reach the files of the machine the test runs on.
ld -m elf_i386 -r $B/o/*.o -o $B/game.o
objcopy --redefine-sym fopen=cmp_fopen $(for s in fclose fputc fputs fread fseek ftell fwrite printf puts; do echo "--redefine-sym $s=cmp_$s"; done) $B/game.o
gcc -m32 -no-pie -static -Wl,-Ttext-segment=0x10000000 -Wl,-z,noexecstack $B/compare.o $B/game.o $B/imports.o -lm -o $B/compare 2> $B/link.log || { grep undefined $B/link.log | sed 's/.*undefined/undefined/' | sort | uniq -c; exit 1; }
$B/compare --list > $B/hooks.txt
python3 tests/compare/describe.py types $B/types.txt
python3 tests/compare/describe.py code $B/compare $B/hooks.txt $B/code.txt
