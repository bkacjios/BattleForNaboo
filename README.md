# Battle for Naboo decompilation

Work toward readable C source for *Star Wars: Battle for Naboo* (PC, 2001).

You need your own copy of the game. The repository holds no game data.

## Progress

Functions of the game with a C version in `src/`. Microsoft's C runtime library is not counted.

<!-- progress: written by tools/progress.py -->
| Area | Done | Total | Left | Share of code size |
|---|--:|--:|--:|--:|
| System layer and renderer | 514 | 514 | 0 | 100.0% |
| Audio | 465 | 465 | 0 | 100.0% |
| Main loop, objects, models | 141 | 231 | 90 | 55.1% |
| AI and other code, mostly not identified yet | 196 | 521 | 325 | 21.4% |
| World, textures, weapons, explosions | 159 | 278 | 119 | 37.4% |
| Menus, speech, cutscenes, medals | 0 | 335 | 335 | 0.0% |
| Effects, HUD, radar, controls | 209 | 376 | 167 | 34.9% |
| **Total** | **1,684** | **2,720** | **1,036** | **42.9%** |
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
| `tools/progress.py` | the progress table above; the pre-commit hook in `tools/hooks/` updates it |
| `annotations/functions/`, `annotations/globals/` | names, prototypes and comments by address, one file per area |
