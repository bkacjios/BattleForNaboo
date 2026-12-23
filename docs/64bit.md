# 64-bit

The native Linux program for 64 bits. Needs clang, lld and LLVM's headers instead of the 32-bit gcc and libraries:

```sh
cmake -S . -B build-linux64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/x86_64-linux.cmake
cmake --build build-linux64    # -> build-linux64/battle_for_naboo_re
RE_BUILD=build-linux64 tools/run_linux.sh
```

## How it works

The game's structures, files and data hold 32-bit addresses, and they keep them: a pointer that is stored in the game's memory
is marked `P32` and takes 4 bytes in every build, while parameters, results and local variables are ordinary pointers. All that
the game points to (the program, the heap, the stacks of its threads) lies between `0x100000000` and `0x1FFFFFFFF`. A stored
address is the low half of the real one, and a compiler plugin (`tools/ptr32/ptr32.cpp`) adds the high half wherever the code
uses it. `long double` is a `double` there.

In new code:

- mark stored pointers: `Craft* P32 owner;`, and what a pointer to a pointer points to: `Craft* P32* list`
- never read a field of the game as `intptr_t`, `size_t` or `long`: they have 8 bytes; use `s32` or `u32`
- the declaration of a function (`RE_FUNC`) has the same parameters as the function: floats, integers and unused ones too. In
  32 bits a mistake often does no harm, in 64 bits it moves the arguments to other registers

## Tools

| Tool | What it does |
|---|---|
| `tools/ptr32/test/run.sh` | tests the plugin |
| `tools/ptr32/mark.cpp` | lists the stored pointers that have no `P32` yet |
| `tools/ptr32/audit.cpp` | lists comparisons and differences of a 32-bit with a 64-bit number, and indices that may be negative |
| `tools/audit_abi.py` | lists declarations that do not fit the function |
| `tools/same_code.py OLD_SRC BUILD_DIR` | compiles the source before and after a change as the hook DLL is compiled, and lists the functions whose machine code differs |

`tests/run.sh` compares the functions with the original as before, in 32 bits.

## On the way to portable C

Portable C needs no plugin and no particular addresses. Files become portable step by step; the build runs with both kinds, and
the plugin can go when no `P32` is left.

1. **Variables.** One that holds pointers leaves the original's data: `RE_VAR` declares it, `RE_VAR_DEF` (or `RE_VAR_DATA`, with
   starting values) makes it. It is a C variable in the standalone builds and has the original's address in the hook DLL. It
   has one name and one type in all files; a file that reads it as something else uses `RE_VIEW`. See `src/re/hook.h`.
   `tools/make_image.py` stops the build if anything still uses the old address. A field of a structure and an element of an
   array are no variables of their own.
2. **Fields.** Every access is by field, never by offset: `v->speed`, not `RE_AT(v + 0x44, f32)`.
3. **Structures.** Without `P32`, with `RE_LAYOUT32(type, size)` in place of `RE_LAYOUT`, and `sizeof` in allocations, copies and
   clears.

The first two change only the notation, so `tools/same_code.py` must find the same machine code.
"Only registers or order" is no proof: look at those functions too when a structure has changed, and run `tests/run.sh`, which
compares them with the original.

### Where it stands

| Step | State |
|---|---|
| 1. Variables | about 260 made; left are some 40, mostly tables with starting values (texts, names) and the ground map |
| 2. Fields | done, but for what has no structure: script bytes, vertex data, packed colours, display-list bytes, buffers |
| 3. Structures | to do |

Step 3 has to decide what to do with pointers that are written into loaded files: the level file (actors, paths, zones, cutscenes),
animations, the ground map, model packages and bitmaps, and the sound directory (`SDIR_ENTRY.addr`). `AiRec.move` is a block of
bytes that must grow, and some 15 tables of MusyX need storage of their own.
