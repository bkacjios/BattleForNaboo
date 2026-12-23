# Battle for Naboo decompilation

Readable C source for *Star Wars: Battle for Naboo* (PC, 2001). All of the game's own functions are decompiled, and the
source builds into a program that plays the game without the original EXE. Next: [the roadmap](docs/roadmap.md).

You need your own copy of the game. The repository holds no game data.

## Progress

Functions of the game with a C version in `src/`. Microsoft's C runtime library is not counted.

<!-- progress: written by tools/progress.py -->
| Area | Done | Total | Left | Share of code size |
|---|--:|--:|--:|--:|
| System layer and renderer | 514 | 514 | 0 | 100.0% |
| Audio | 465 | 465 | 0 | 100.0% |
| Main loop, objects, models | 231 | 231 | 0 | 100.0% |
| AI, terrain, level objects | 521 | 521 | 0 | 100.0% |
| World, textures, weapons, explosions | 278 | 278 | 0 | 100.0% |
| Menus, speech, cutscenes, medals | 334 | 334 | 0 | 100.0% |
| Effects, HUD, radar, controls | 372 | 376 | 4 | 99.9% |
| **Total** | **2,715** | **2,719** | **4** | **99.9%** |
<!-- /progress -->

## Setup

The repository sits in a folder beside the game data, which stays out of it:

| Folder | Content |
|---|---|
| `decomp/` | this repository |
| `originals/` | the disc image |
| `work/cd/`, `work/game/` | the files on the disc; the installed game |
| `work/bin/` | the binaries to analyze: `bfn_game.exe`, `bfn_launcher.exe`, `LecSetup.dll` |
| `work/extracted/` | the resources of `data.bin`, one file each |
| `analysis/ghidra/` | Ghidra project and exports |

```sh
tools/unpack_disc.py "Star Wars - Battle for Naboo (USA).zip"    # originals/ and work/
tools/extract/extract.sh ../work/game ../work/extracted          # data.hdr + data.bin
```

Needs `python3`, `7z`, CMake, a C++20 compiler and Ghidra in `/opt/ghidra`.

```sh
git config core.hooksPath tools/hooks                            # keeps the progress table up to date at each commit
tools/setup_wine.sh                                              # Wine prefix, disc drive, registry
cmake -S . -B build -G Ninja && cmake --build build              # build/bfn_re.dll (i686-w64-mingw32-gcc)
tools/run_game.sh -- 1                                           # the game with our functions, straight into level 1
```

### Tests

```sh
tests/run.sh                                                     # about two minutes
```

They run every function of the original and ours on the same made-up memory, without starting the game, and compare the
calls with their parameters, the results and everything written. `tests/compare/known.txt` lists the differences that are
no mistakes, with the reason. Needs a 32-bit `gcc` on Linux and `python3` with `capstone` and `clang`.

### Standalone EXE

```sh
cmake -S . -B build-exe -G Ninja -DRE_STANDALONE=ON              # -DRE_ORIGINAL_EXE=<your BFN.EXE>
cmake --build build-exe                                          # build-exe/Battle for Naboo RE.exe
tools/run_game.sh --standalone                                   # or copy it into the game's data_pc folder
```

It takes the game's data from your copy of the original EXE and needs `python3` with `pefile`. Never publish it: it contains that
data. It has some fixes and needs no disc; [Differences from the original](docs/deviations.md) lists them and their switches.

### Native Linux

```sh
cmake -S . -B build-linux -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/i686-linux.cmake
cmake --build build-linux                                        # build-linux/battle_for_naboo_re
tools/run_linux.sh                                               # the game, without Wine; a number starts with that level
```

[The 64-bit version](docs/64bit.md) builds and runs too, and is on the way to portable C.

A 32-bit program over SDL3 and bgfx (Vulkan or OpenGL). Needs GCC with 32-bit libraries (`multilib` on Arch). The same standalone
build otherwise: never publish it either.

## How it works

`bfn_re.exe` is the original EXE plus one import: `bfn_re.dll`. When the DLL is loaded, it sends each original function that
has a C version in `src/` to that version; the rest stays original. `RE_DISABLE=name,name` (or `all`) switches C versions
off again, to compare. `src/re/hook.h` explains the macros.

## Tools

| | |
|---|---|
| `tools/fn.py ADDR\|NAME [--c] [--ghidra]` | one function: annotated disassembly, our C, Ghidra's decompile |
| `tools/check.sh FILES...` | before a commit: builds HEAD plus these files and compares the hooked functions with the original (stack cleanup, branches, calls) |
| `tools/apply.sh` | applies the types in `src/` and `annotations/` to the Ghidra project and exports it again |
| `tools/run_game.sh` | runs the game; `--headless`, `--shot` and `--timeout` on a virtual screen, `--original` without our code |
| `tools/make_image.py`, `tools/check_image.py` | the original's data for the standalone EXE; checks that no original address is left in it |
| `tools/progress.py` | the progress table above; the pre-commit hook in `tools/hooks/` updates it |
| `annotations/functions/`, `annotations/globals/` | names, prototypes and comments by address, one file per area |
