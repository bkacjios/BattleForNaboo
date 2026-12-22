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

## The modern renderer (`RE_MODERN_RENDERER`)

Direct3D 7 stays the default. The choices are environment variables for now; without one, the value of the name in brackets
among the launcher's settings counts.

| what | original | RE_MODERN_RENDERER |
|---|---|---|
| Graphics API | Direct3D 7 | also Direct3D 11, Direct3D 12, OpenGL 4.3 and Vulkan: `-v d3d11`, `d3d12`, `opengl` or `vulkan` on the command line, or `RE_VIDEO` (`Renderer`) |
| Antialiasing | none | `RE_AA` (`Antialiasing`): 2, 4 or 8 samples, also on the edges of see-through textures |
| Texture filter | bilinear, smaller levels only for textures that bring them | `RE_FILTER` (`Filtering`): `mipmaps` or `anisotropic` for all textures |
| See-through texture edges | coloured outline when smoothed (bluish around trees) | clean edges |
| Lighting | on the CPU, per vertex | `RE_LIGHTING` (`Lighting`): `vertex` does the same on the GPU, `pixel` per pixel. The ground's light is worked out by the game per vertex and stays as it is |

## Enhancements (`RE_ENHANCEMENTS`)

| what | original | RE_ENHANCEMENTS |
|---|---|---|
| Display | exclusive full screen, the monitor changes its resolution | borderless over the monitor. Alt+Enter or F11 switches to a window and back. `RE_WINDOWED=1` starts in a window, `RE_WINDOWED=0` is the original's full screen |
| Resolution | what the launcher stored, from the first 32 modes of the graphics card; without the launcher 640x480 | the launcher's choice in 32-bit colour; without one the monitor's resolution, best detail and 32-bit textures. `RE_RESOLUTION=1920x1080` sets any size of at least 640x480. With Direct3D 7 at most 2048 pixels, which larger monitors get in their own shape |
| Wide screens | the 4:3 picture is stretched to the width | missions, cutscenes and the hangar show more at the sides. The display keeps its shape: craft and ammunition stay at the left edge, the radar at the right one. Menus, texts and logos keep 4:3 in the middle, menus with black sides. 5:4 modes are as in the original |
| Ground in view | lists for 100 rows of the map, written past their end by a very wide view | 1024 rows |
| Focus | the game stops when it loses the focus | it goes on, with sound, and takes no input until it has the focus again |
| Mouse | the game has it all the time | only in missions that are not paused |
| Alt+F4 | a key of the game | ends the game, like the close button |
| Screen saver | can start while playing with a joystick | not while the game has the focus |
| Scaling of Windows | the picture is scaled up on monitors set to more than 100 % | real pixels |
