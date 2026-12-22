# Differences from the original

Without the switches below the code behaves like the original PC game, bugs included (marked `Quirk:` in the source). Each
switch is a CMake option. The hook DLL has them off by default, the standalone EXE on, unless noted.

| Switch | What it is for |
|---|---|
| `RE_FIXES` | fixes for bugs of the original |
| `RE_NO_CD` | starts without the disc in the drive |
| `RE_ENHANCEMENTS` | things the original never did |

`RE_MODERN_RENDERER` and `RE_SDL` are off everywhere until they are finished.

A fix keeps the original code beside it: `#ifdef RE_FIXES ... #else <original> #endif`.

## Different in every standalone build (`RE_STANDALONE`)

| what | original | standalone |
|---|---|---|
| Program name | from the command line; cut at the first blank, which breaks folders with blanks | always `BFN` (`BFN.LOG`, `BFN_ENABLE_LOGFILE`) |
| C library | MSVC 6 | MinGW's; `qsort` and `bsearch` are written like MSVC's, because the order of equal elements shows |
