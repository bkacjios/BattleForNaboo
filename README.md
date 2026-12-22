# Battle for Naboo decompilation

Work toward readable C source for *Star Wars: Battle for Naboo* (PC, 2001).

You need your own copy of the game. The repository holds no game data.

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

## Tools

| | |
|---|---|
| `tools/fn.py ADDR\|NAME [--ghidra]` | one function: annotated disassembly, and Ghidra's decompile |
| `tools/apply.sh` | applies `types/` and `annotations/` to the Ghidra project and exports it again; `FRESH=1` imports the EXE first |
| `annotations/*.tsv` | names, prototypes and comments of functions and globals, by address |
