# 64-bit

The native Linux program and the Windows EXE for 64 bits: plain C, built by an ordinary gcc or clang, with 8-byte pointers, an
ordinary heap and ordinary threads, at any address.

```sh
cmake -S . -B build-linux64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/x86_64-linux.cmake     # -DRE_COMPILER=clang for clang
cmake --build build-linux64    # -> build-linux64/battle_for_naboo_re
RE_BUILD=build-linux64 tools/run_linux.sh

cmake -S . -B build-win64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/x86_64-w64-mingw32.cmake -DRE_STANDALONE=ON -DRE_SDL=ON
cmake --build build-win64      # -> build-win64/Battle for Naboo RE x64.exe
```

`-DRE_APPIMAGE=ON` on Linux (32 bits too: `cmake/i686-linux.cmake`) also packs an AppImage, `Battle_for_Naboo-x86_64.AppImage`, with the game's data from
`RE_APPIMAGE_GAME_DIR` (default: the folder of `RE_ORIGINAL_EXE`): never publish it. It runs with glibc 2.39 (SteamOS 3.6) and
later. Settings and saves are in `~/.local/share/battle-for-naboo-re`. Needs `mksquashfs` and downloads the AppImage runtime.

The Windows EXE has no Direct3D 7, which 64-bit Windows does not have: it starts with Direct3D 11. It writes the place of a crash
to `bfn_hooks.log`.

The same source makes the 32-bit builds, where every structure still has the original's layout and most functions are the same
machine code as before.

## How it works

- **Structures.** One with pointers is larger than the original's. `RE_LAYOUT(type, size)` checks a size that all builds share,
  `RE_LAYOUT32` one that holds in 32 bits only. Code uses `sizeof` and fields, never the original's numbers.
- **Variables.** One that holds pointers does not fit where the original has it. `RE_VAR` declares it, `RE_VAR_DEF` (or
  `RE_VAR_DATA`, with starting values) makes it: a C variable in the standalone builds, the original's address in the hook DLL.
  It has one name and one type in all files. `tools/make_image.py` stops the build if anything still uses the old address.
- **Tables of the program.** The original's data (`re_image`) stays 32 bits wide. A pointer in it is a word that
  `RE_IMAGE_PTR(word)` turns into a real one.
- **Files.** They hold 32-bit offsets. In 32 bits they become pointers where they are, as in the original; in 64 bits the
  structures are built next to the file: `Level_Build` and `Cutscenes_Build` (`src/world/l3d.c`), `GroundMap_Build`
  (`src/world/terrain_load.c`), `Package_Build` (`src/main/model.c`), `Anim_Build`, `HalTexInfo_FromFile`, `Bitmap_Native`,
  `Menu_LoadTextureSet`. The types that end in `File` describe the files. The records of the actors, zones and paths are used
  where they are; their links are read with `Record_At` (`src/world/record.h`) and functions like `Actor_Name`.
- `long double` is a `double`, as with the original's compiler. The C library's `cosl` and the others have another one, so
  `src/re/prelude.h` replaces them with `cos` and so on.
- Windows' `CRITICAL_SECTION` is larger than in 32 bits: each is a `RE_VAR`. `long` has 32 bits there, 64 on Linux: use neither.

In new code:

- an address is a pointer or a `uintptr_t`, never a `u32`
- an index that can be -1 is signed: as a `u32` it wraps around in 32 bits only
- the declaration of a function (`RE_FUNC`) has the same parameters as the function, floats, integers and unused ones too: in 64
  bits a mistake moves the arguments to other registers

## Tools

| Tool | What it does |
|---|---|
| `tests/pointers/check.py` | searches the source for code that works with 32-bit pointers only |
| `tests/pointers/layout.py` | finds blocks of the original's data that are too small in 64 bits |
| `tools/audit_abi.py` | lists declarations that do not fit the function |
| `tools/same_code.py OLD_SRC BUILD_DIR` | compiles the source before and after a change as the hook DLL is compiled, and lists the functions whose machine code differs |
| `tests/run.sh` | compares the functions with the original, in 32 bits |

To look for wrong memory accesses, build with `-DCMAKE_C_FLAGS="-fsanitize=address,bounds"`.
