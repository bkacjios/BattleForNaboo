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

## Native Linux (`src/linux`)

| what | Windows | Linux |
|---|---|---|
| Window, keyboard, mouse | Windows, DirectInput | SDL |
| Graphics | Direct3D 11 with SDL, else Direct3D 7, unless another one is chosen | Vulkan, or OpenGL (`RE_VIDEO=opengl`); no Direct3D |
| Where the game is | the EXE's folder | `RE_GAME_DIR`, else the current folder, else the program's |

## SDL3 (`RE_SDL`)

| what | original | RE_SDL |
|---|---|---|
| Settings | in the registry, written by the launcher | `bfn_re.ini` in the game's folder, a text file. The first start copies what the registry has |
| Where the game is | the current folder | the EXE's folder, or `data_pc` in it, from wherever it is started. No installation |
| Joysticks and pads | DirectInput, only those there at the start | SDL: also pads that DirectInput does not see (Steam Input), each trigger by itself, plugged in at any time |
| Force feedback | on DirectInput sticks, the same quarter of a second for everything | rumble on pads and sticks, by what happens: a hit, touching the ground (by angle), ramming, going down, exploding |
| Sound | DirectSound, mixed 0.14 s ahead | SDL, mixed 0.045 s ahead; moves along when the default device changes |

## The modern renderer (`RE_MODERN_RENDERER`)

Direct3D 7 stays the default, but with `RE_SDL` it is Direct3D 11: Direct3D 7 does not start on every current Windows. All of it can be chosen in the game: Options, "Graphics".
The choices are saved by the names in brackets among the launcher's settings; a new renderer is used from the next start. The
environment variables go first.

| what | original | RE_MODERN_RENDERER |
|---|---|---|
| Graphics API | Direct3D 7 | also Direct3D 11, Direct3D 12, OpenGL 4.3 and Vulkan: `-v d3d11`, `d3d12`, `opengl` or `vulkan` on the command line, or `RE_VIDEO` (`Renderer`) |
| Antialiasing | none | `RE_AA` (`Antialiasing`): 2, 4 or 8 samples, also on the edges of see-through textures |
| Texture filter | bilinear, smaller levels only for textures that bring them | `RE_FILTER` (`Filtering`): `mipmaps` or `anisotropic` for all textures |
| See-through texture edges | coloured outline when smoothed (bluish around trees) | clean edges |
| Lighting | on the CPU, per vertex | `RE_LIGHTING` (`Lighting`): `vertex` does the same on the GPU, `pixel` per pixel. The ground's light is worked out by the game per vertex and stays as it is |
| Shadows | pictures of the craft's shape laid on the ground | `RE_LIGHTING=raytraced` or `dynamic`: in levels with open ground everything solid casts the sun's shadow, by rays or by a shadow map. Streets and rooms keep the original's |
| Ambient occlusion | none | `RE_AO` (`AmbientOcclusion`): `ssao`, `hbao` or `gtao` darken corners and folds |

## Bug fixes (`RE_FIXES`)

What a player can see or hear, or what can crash or hang:

| bug in the original | fix | where |
|---|---|---|
| A new object when all 192 are in use and none can be given up is taken from in front of the free list; nor does anything check that a list node is left | the object is not created | `Obj_Create`, `List_Create`, `List_Insert` |
| "No object" is also the first id of the last list node, so it can find an object that has nothing to do with it; deleting by an old id deletes whatever has the node now | the last node never gets that id; old ids are refused | `Node_InitPool`, `Obj_Delete` |
| The random crash in level 18: after a frame of over a third of a second a flapping enemy takes its picture from behind the table of its pictures, and the renderer reads address 0x30 | it stays within the table | `AiFlapper_Handler` |
| Scenery in view but too far away takes a model instance without being counted; with more than 128 in view, instances that are about to be drawn are freed | such scenery waits | `StaticActors_Draw` |
| Rooms: portals that reach behind the camera are clipped to the middle of the screen, from leftover values | clipped where they cross the camera's plane | `Portal_Project` |
| Rooms: only 32 of the 64 places for rooms still to be visited can be told apart; the table of visible rooms clears its time stamps in the wrong place; no check for a free object | 64; the right place; the room is left out | `src/main/room.c`, `src/main/room_cache.c` |
| Craft that fall apart explode at the origin of the map instead of where they are | at the craft | `AiMove_StartCrash`, `AiMove_UpdateCrash` |
| Blue light uses the green of the surface's colour | blue | `light_ShadeVertices` |
| Of several opaque sprites with one texture only one is drawn | all | `hal_BuildSpriteDL` |
| A tinted model's quads take their fourth corner's colour from the first | from the fourth | `Model_SetCloneColour` |
| The sky dome reads a vertex past the end of each quad | the first one again | `Sky_BuildDome` |
| A large ball of quads draws more of them than there are | the 256 it has | `Sfx_SpawnBurstSphere` |
| The ground at the edge of the map reads the row behind its last vertices | there is one | `Ground_SetStart` |
| The marks of engines and glows go past the end of the list when a level of detail has fewer objects, and change what is there | stop at the end | `Model_MarkGlows` |
| Sweeps over the ground read outside the map and write past a list of 100 cells | they end there | `Ground_Sweep`, `Ground_HitSegment`, `StaticCells_Has` |
| Collision shapes made from models: written past their end if an object has several meshes, mixed up if the model has several objects, and never freed | counted, kept apart, freed | `CollideMesh_Add`, `CollideMesh_Remove` |
| Lists written past their end: particle groups, speech choices, subtitle rows, bitmaps, text tiles, the texture pool, 3D sound groups | checked; the bitmap list grows | `QupaCreate`, `Script_SpeakOne`, `Subtitles_Show`, `BitmapList_Add`, `TextSet_Layout`, `TexPool_Get`, `s3dAddRunning` |
| A word wider than the line makes the text layout run past the start of the text | the word is not wrapped | `TextSet_Layout` |
| Missing models, objects, targets and views are used all the same | left out | `SphereCreate`, `SphereUpdate`, `ChunkCreate`, `Sfx_SurfaceHeight`, `Particle_Spawn`, `GroundShadow_Project`, `ModelGlow_Draw`, `Missile_PickTarget`, `AiSys_Create`, `AiSpawner_Spawn`, `hal_CompileObject` |
| Closing the program in a level crashes: the craft is freed after the memory manager has ended | it ends quietly | `Players_Exit` |
| Loops that may never end: unused lights, the gallery without entries, unknown display list commands, blank frames in one memory mode | they end | `LightSet_Animate`, `Gallery_InitMenu`, `d3d_ExecuteDL`, `Video_ShowBlankFrames` |
| Joystick: the axes and the hat are those of the first one, whichever is selected; a centred hat counts as pressed | the selected one; nothing pressed | `Ctrl_Update`, `Ctrl_GetPovButtons`, `Ctrl_IsJoyButtonPressed` |
| Menus: the records' yes/no line and the sliders keep their 640x480 size in other resolutions | scaled | `Records_UpdateMenu`, `Slider_Alloc` |
| Accented letters read in front of the character tables | they do not | `Font_AdjustAdvances`, `src/main/lngm.c` |
| Sound: a clipped right sample takes the left one's sign (crackle), pans to the left go wrong, layered sounds take their pan from the wrong table, reverb starts with leftovers | right | `salOutFloat`, `mac_SlidePan`, `synthStartSound`, `salSetReverb` |
| Speech at 16000 Hz writes past its static buffers | larger buffers | `src/musyx/speech_player.c` |
| Threads: messages are taken from a queue without its lock, a full queue is overwritten, a failed thread stays in the list | locked, refused, taken out | `src/gsys/gsys_thread.c` |
| A search for files that has ended leaves the file system locked for the other threads | unlocked | `gsys_FindNext` |
| Memory: the arena's back links are wrong after a split or a merge, large blocks are never given back to Windows, a failed allocation is written to | right links, given back, returns NULL | `src/gsys/gsys_arena.c`, `src/gsys/gsys_memory.c` |
| Smaller reads and writes at the wrong place, and values read before they are set | right place, or set | below the table |

The last row: `Texture_LoadSet`, `JpegDec_ParseDHT`, `Spline_Get`, `hal_SplineEval`, `hal_BlitRGB24To32`, `d3d_TransformVertices`,
`Menu_ReloadPictures`, `Controls_UpdateChoose`, `BitmapList_Remove`, `TextTable_Load`, `TextTable_Free`, `Model_CloneSingleInst`, the
menu's reflection in `src/main/score.c`, `Ai_SelectTarget`, `ThrustDust`, `StaticActor_Get`, `StaticActor_GetRecord`,
`StaticActor_GetBoxes`, `resthread_DoLoad`, `gsys_FFPlayEffect`, `PcRegistry_ReadValue`, `dataAddSampleReference`,
`grpListReverse`, `mcmdSendFlag`, `mcmdSetupLfo`, `sndStreamFree`, `sndUpdateEmitter`.

Oddities that do no harm, and those that belong to how the game plays, stay as they are.

## Enhancements (`RE_ENHANCEMENTS`)

| what | original | RE_ENHANCEMENTS |
|---|---|---|
| Frame rate | much of the game advances per frame, so it plays faster or differently at high rates: camera, turning limits, drag, missiles, guns, damage from scraping, particles, fades | as at 30 frames per second, whatever the rate. `RE_MAX_FPS=60` sets a limit |
| Display | exclusive full screen, the monitor changes its resolution | borderless over the monitor. Alt+Enter or F11 switches to a window and back. `RE_WINDOWED=1` starts in a window, `RE_WINDOWED=0` is the original's full screen |
| Resolution | what the launcher stored, from the first 32 modes of the graphics card; without the launcher 640x480 | the launcher's choice in 32-bit colour; without one the monitor's resolution, best detail and 32-bit textures. `RE_RESOLUTION=1920x1080` sets any size of at least 640x480. With Direct3D 7 at most 2048 pixels, which larger monitors get in their own shape |
| Wide screens | the 4:3 picture is stretched to the width | missions, cutscenes and the hangar show more at the sides. The display keeps its shape: craft and ammunition stay at the left edge, the radar at the right one. Menus, texts and logos keep 4:3 in the middle, menus with black sides. 5:4 modes are as in the original |
| Ground in view | lists for 100 rows of the map, written past their end by a very wide view | 1024 rows |
| Focus | the game stops when it loses the focus | it goes on, with sound, and takes no input until it has the focus again |
| Mouse | the game has it all the time | only in missions that are not paused |
| Joystick without the launcher | off | the first one is used |
| Mouse in menus | works as cursor keys | a pointer in the menus and the pause menu, but not for the codes and the choice of a craft: it chooses items, answers questions, drags sliders. On the level select a click on the picture starts the level, one left or right of it turns to another. Moving the mouse no longer steps through the choices |
| Holding up or down in menus | one step | on the pages with the pointer another step every 350 ms |
| Start in menus | ignored on the controls and results pages | selects there too |
| Keys for steering | the cursor keys | also IJKL, with left Ctrl to fire and the number pad's Enter for the secondary weapon, and the number pad's 8, 4, 6 and 2, with 0 and right Alt: those of Rogue Squadron. A key that the player has given to something else keeps that |
| Controls of Xbox-style pads | defaults of a flight stick: no pause, no views, no throttle on the triggers | A thrust, X fire, B secondary weapon, Y view, left and right shoulder button sharp turn and roll, triggers brake and thrust, Start pause and on again, d-pad up the view from behind, left the close one, right the cockpit: the layout of the Rogue Squadron decompilation. The d-pad also moves in the menus. Players who never changed the joystick's controls get these; the others keep theirs, and "defaults" in the controls menu sets them |
| Alt+F4 | a key of the game | ends the game, like the close button |
| Screen saver | can start while playing with a joystick | not while the game has the focus |
| Scaling of Windows | the picture is scaled up on monitors set to more than 100 % | real pixels |
