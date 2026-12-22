// RE_MODERN_RENDERER: a second driver beside Direct3D 7 (1), on bgfx: Direct3D 11/12, OpenGL or Vulkan. Not original code. The
// HAL calls these functions where it calls d3d_* and d3dtex_* for the other one.
//   modern_dev.c      the render thread, modes, the front and back picture, the frame buffer for the game's own writes
//   modern_exec.c     display lists: transform, clipping, lighting and states as in dx_glue/d3d_exec.c and d3d_draw.c
//   modern_tex.c      textures
//   modern_options.c  the choices: which API, antialiasing, filter, lighting ...
#pragma once
#include "re/hook.h"
#include "hal/hal.h"
#include "dx_glue/d3d.h"
#include "gsys/gsys.h"

typedef uint64_t u64;

enum { HAL_DRIVER_MODERN = 2 };       // g_halDriverType
enum { VIDEO_DRIVER_MODERN = 3 };     // VideoDeviceList.driverType (2 Direct3D 7)

// ---- HAL interface (modern_dev.c) ----
int  modern_FindApi(const char* name);    // d3d11, d3d12, opengl, vulkan; -1: none of them
u8   modern_Init(s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync, u32 api);
u8   modern_SetMode(s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync);
void modern_Shutdown(void);
void modern_SetupWindow(void);         // instead of ddraw_Init
void modern_Flip(void);
u8   modern_LockFrameBuffer(u8 back, HalFrameBufferInfo* info);
u8   modern_UnlockFrameBuffer(void);
void modern_ShellResize(void);        // menu_scale.c: the same mode in the new real size, with the menu still on screen
void modern_Repaint(void);            // the window was uncovered or resized

// ---- display lists (modern_exec.c) ----
u8   modern_RenderFrame(u8* dl);
void modern_SetFogColor(u8 r, u8 g, u8 b);
void modern_SetFogRange(f32 start, f32 density);
u8   modern_SetGamma(f32 gamma);                       // hal_SetGamma: the window's picture ^ (1.3 / gamma), from the next frame
void modern_ResetState(void);         // new mode: the states a new Direct3D device has
void modern_ScaleView(s32 oldW, s32 oldH);              // the pictures have another size, the mode is the same
int  modern_AllocVerts(void);
void modern_FreeVerts(void);
void d3d_UpdateParticles(const u8* p, u32* age);        // dx_glue/d3d_exec.c: display list command 0x61

// ---- textures (modern_tex.c) ----
void modern_TexInit(void);
void modern_TexFreeAll(void);
void modern_TexFree(u16 tex);
u16  modern_TexCreate(u16 oldTex, u8** mip, const u8* palette, u16 w, u16 h, u32 flags, u8 mipCount, u8 alphaShift,
                      const u32* key, const char* name);
void modern_TexReadBack(u16 tex, u8* dst);
void modern_TexUnlock(const HalTexLock* lock, const u8* src);
void modern_TexConvertFrame(u16 tex, u8* dst, u8** mip, const u8* palette);
void* modern_TexLockSurface(u16 tex);
void modern_TexUnlockSurface(u16 tex);
void modern_TexGetPixelFormat(u16 tex, HalPixelFormatDesc* out);

// ---- options (modern_options.c) ----
enum { MODERN_FILTER_ORIGINAL, MODERN_FILTER_MIPMAPS, MODERN_FILTER_ANISOTROPIC, MODERN_FILTERS };
// On the CPU, per vertex or pixel on the GPU, or per pixel with ray-traced sun shadows (modern_rt.c)
// "Dynamic" is the same with the models' shadows from a picture of the depth as the sun sees them (a shadow map). From
// ray traced on there are sun shadows. The numbers are what is saved; 4 was "ray traced + AO" (modern_LoadOptions).
enum { MODERN_LIGHT_ORIGINAL, MODERN_LIGHT_VERTEX, MODERN_LIGHT_PIXEL, MODERN_LIGHT_RAYTRACED, MODERN_LIGHT_DYNAMIC = 5,
       MODERN_LIGHTS };
// Ambient occlusion in screen space (fs_post.sc), from the distances in the second picture: SSAO samples a half sphere,
// HBAO looks for the horizon along 4 directions, GTAO integrates the visible arc of 2 slices of it.
enum { MODERN_AO_OFF, MODERN_AO_SSAO, MODERN_AO_HBAO, MODERN_AO_GTAO, MODERN_AOS };
enum { MODERN_FOG_ORIGINAL, MODERN_FOG_DISTANCE, MODERN_FOGS };     // original: by the depth; distance: from the eye
typedef struct ModernOptions { u8 samples, filter, lighting, ao, fog; } ModernOptions;   // samples: 0 (off), 2, 4 or 8
extern ModernOptions g_modernOptions;
void modern_LoadOptions(void);
int  modern_ChosenApi(void);                            // which renderer: an index for modern_Init; -1: Direct3D 7
char* modern_ChooseApi(char* commandLine);              // -v NAME; before anything asks for the chosen one. What follows it
int  modern_SavedDisplay(int other);                    // DISPLAY_... (dx_glue/windowed.h); other: none is saved
void modern_SaveDisplay(int display);
void modern_SavedWindow(u32* w, u32* h, int* maximized); // unchanged if none is saved
void modern_SaveWindow(u32 w, u32 h, int maximized);    // w 0: the size stays
int  modern_SizePending(void);                          // the pictures do not fit the window yet (menu_scale.c)
int  modern_OptionsPending(void);                       // nor the options

int  modern_Antialiasing(void);                         // samples in use, fewer than chosen if the card has no more

// ---- between the files ----
typedef struct ModernTexScale { f32 uScale, vScale, uBias, vBias; } ModernTexScale;

// A run of triangles with the same states. Filled by modern_exec.c, drawn on the render thread.
typedef struct ModernDraw {
    u64 state;                // BGFX_STATE_*
    u32 sampler;              // BGFX_SAMPLER_*
    u32 fogColor;             // r | g << 8 | b << 16
    u16 scissor[4];           // x, y, width, height
    u16 texture;              // index of modern_tex.c, 0xffff: none
    u8  colorSource, alphaSource;   // 0 vertex, 1 texture, 2 both multiplied
    u8  dropAlpha0, fog;
    u8  clipSpace;            // the vertices are in clip space (vs_game.sc), not in pixels
    u8  shadowed;             // ray-traced sun shadows of group (shadowed & 0x7f) - 1 fall on it (modern_rt.c); 0 none;
                              // 0x80: it is terrain, which other terrain does not shadow
    f32 pixel[4];             // clip space: pixel x = x / w * [0] + [1], pixel y = y / w * [2] + [3]
    f32 fogZ[4];              // clip space: z where the fog starts, 255 / (its end - start); fog "distance": the
                              // distance from the eye where it starts, 1 / (its end - start), 0: by the depth
    u32 first, count;         // vertices; not compared
} ModernDraw;

u8   modern_TexInfo(u16 tex, u32* flags, ModernTexScale* scale);   // 0: no such texture
u16  modern_TexBind(u16 tex);              // render thread: the bgfx handle; uploads a changed texture
void modern_TexDestroyPending(void);                               // render thread
// What vs_game.sc gets: the Direct3D 7 vertex, and for lighting on the GPU the position and normal in the object's space and
// the row of the light texture (light_PackForGpu) with the lights; row -1: not lit there, the colour is final.
typedef struct ModernVert {
    D3DTLVert tl;
    f32 pos[3], row;
    f32 normal[3];
    f32 view[4];              // position in view space and object (modern_RtAddTri), for the shadow rays (ModernDraw.shadowed)
} ModernVert;
// A row of the light texture (light.c): the number of lights in texel 1, then per light (type, rangeXf, -, 1 if it has a
// range), position or direction in the object's space, -, colour.
enum { LIGHT_GPU_MAX = 32, LIGHT_GPU_TEXELS = 2 + 4 * LIGHT_GPU_MAX };
int  light_PackForGpu(f32* out);
void light_GpuArrays(const void** verts, u8* vertsFloat, const void** normals, u8* normalsFloat);
enum { MODERN_LIGHT_ROWS = 1024 };        // sets of lights in a frame; beyond them the CPU lights

// Ray-traced sun shadows (modern_rt.c). The solid triangles of views seen through one camera make a group, with a
// hierarchy of its own; all of them as texels, MODERN_RT_WIDTH per row.
enum { MODERN_RT_MAX_TRIS = 0x20000, MODERN_RT_WIDTH = 2048, MODERN_RT_TEXELS = MODERN_RT_WIDTH * 512, MODERN_RT_GROUPS = 8 };
// Lighting "dynamic": the shadow map of one group, the level's. MODERN_SUN_TILES squares, each around the eye and wider than
// the one before, 2 x 2 in one picture.
enum { MODERN_SUN_TILES = 4, MODERN_SUN_TILE = 1536 };
typedef struct ModernRt {
    const f32* texels;        // NULL: no shadows this frame
    u32 texelCount, triBase;  // triBase: texel of the first triangle
    s32 root[MODERN_RT_GROUPS];        // node of each group's hierarchy; -1: none (no triangles or no sun)
    u8  lit[MODERN_RT_GROUPS];         // the group has a sun: its shadows are drawn
    f32 reach[MODERN_RT_GROUPS];       // > 0: only what is nearer shadows (modern_RtNoteSun); 0 all
    f32 dark[MODERN_RT_GROUPS];        // > 0: how much a shadow takes of what its artist lit; 0: down to the terrain's
    f32 toSun[MODERN_RT_GROUPS][3];    // view space
    f32 terrainLum;                    // the terrain's mean brightness, 0..1: what its colours are brought to (game_fs.sh)
    // The level's heights (World_GetHeight at every sample, 0.5 apart from the level box's corner): terrain shadows from
    // them (raytrace.sh), not from its triangles, which only come where the view looks, coarse.
    const f32* heights;                // NULL: none
    u32 heightW, heightH, heightVersion;   // heightVersion changes with the level
    f32 heightMinX, heightMinZ;
    u8  heightfield[MODERN_RT_GROUPS]; // the group's views are of the level
    f32 toWorld[MODERN_RT_GROUPS][12]; // view -> world, rows of rotation and translation
    f32 up[MODERN_RT_GROUPS];          // 1: higher ground has a greater y, -1 a smaller one
    // How high the ground's shadows reach at each of the heights (modern_shade.c), for the groups whose sun they are of.
    const f32* shade;                  // two per height; NULL: not worked out (yet), the pixels walk over the heights
    u32 shadeVersion;                  // changes with them
    u8  shaded[MODERN_RT_GROUPS];
    // Lighting "dynamic" (modern_RtSunMap): the triangles for the shadow map and where they go in it.
    s32 sunGroup;                      // -1: no shadow map
    const f32* sunVerts;               // three per triangle: view space, object + 1
    u32 sunVertCount;
    f32 sunAxes[12];                   // view space -> x, y across the map, z toward the sun
    f32 sunTiles[MODERN_SUN_TILES][4]; // middle x, y, half the side, the side of a texel
    f32 sunDepth[2];                   // the least and the greatest z
    // Not only for the ray tracing: what the frame's post passes need (modern_dev.c's Shade).
    u8  ao;                            // MODERN_AO_*: ambient occlusion in screen space
    f32 lens[4];                       // the largest 3D view's: view x / z = (pixel x - lens[1]) * lens[0], y the same
                                       // with lens[3] and lens[2]; lens[0] 0: none
} ModernRt;
int  modern_RtShadows(void);   // the modern renderer draws ray-traced sun shadows: the game's own are left out
void modern_RtNoteCamera(const HalMatrix* camera);   // hal_RenderView: the camera of the frame's next view; NULL: frame done
void modern_RtNoteSun(const f32 along[3], f32 reach, f32 dark);   // a sun of our own for the next view noted, which has
                                                     // none: the way its light goes, in the world (the hangar,
                                                     // select_craft.c); only what is nearer than reach shadows (> 0; 0:
                                                     // all); its shadows take dark of what its artist lit (0..1)
void modern_RtBegin(void);
int  modern_RtGroup(void);                    // a new group, the triangles from now on in it; -1: no more groups
void modern_RtSetSun(int group, const f32* toSun);
void modern_RtSetReach(int group, f32 reach, f32 dark);   // only what is nearer shadows the group; dark: ModernRt.dark
void modern_RtNoCast(const void* object);   // this frame the model casts no sun shadows (it takes them): the hangar's room
int  modern_RtIsNoCast(const void* object);
void modern_RtNoCastMatrix(const void* modelView);   // hal_DrawNodeList: a part of such a model is drawn with this matrix   // only what is nearer shadows the group (ModernRt.reach)
int  modern_RtHasSun(int group);
// View space, into the newest group. front: 1 or -1, the side (b - a) x (c - a) points to, or the other, is the only one
// that casts (a culled polygon is not drawn from behind: a ground decal does not shadow the ground dipping under it); 0
// both sides.
// object: none of an object's triangles shadow the object (its shading is the artist's), nor terrain terrain.
void modern_RtAddTri(const f32* a, const f32* b, const f32* c, int terrain, int front, u32 object);
int  modern_RtBuild(ModernRt* out, int dynamic);   // dynamic: no hierarchy, modern_RtSunMap has the triangles
void modern_RtSunMap(ModernRt* rt);           // after its toWorld and heightfield are known
void modern_RtFree(void);

void modern_Submit(const ModernVert* verts, u32 vertCount, ModernDraw* draws, u32 drawCount, const f32* lightRows,
                   u32 lightRowCount, u8 lightMode, const ModernRt* rt);   // into the back picture; lightMode MODERN_LIGHT_*
