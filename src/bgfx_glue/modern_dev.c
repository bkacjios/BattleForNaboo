// RE_MODERN_RENDERER: the device side of the driver.
//
// bgfx wants all its calls from one thread and OpenGL contexts belong to one, but the HAL is called from three: the window
// thread (start and end), the game thread (modes, frames) and the cursor's timer thread (frame buffer). So one thread of our
// own (RenderThread) makes every bgfx call; Call() runs a function there and waits for it.
//
// As with DirectDraw there is a back picture, which the display lists draw into, and a front picture, which is on screen;
// modern_Flip exchanges them. Frame(1) also copies the front picture to the window.
//
// The 2D shell (menus, movies) writes pixels to the locked front buffer. It gets a 16 or 32 bit picture in memory (s_soft) of the
// size the game believes in; on unlock it is drawn over the front picture. The back buffer is only locked to read it
// (hal_CaptureScreen).
#ifdef RE_MODERN_RENDERER
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <bgfx/c99/bgfx.h>
#include "bgfx_glue/modern.h"
#include "bgfx_glue/shaders/shaders.h"
#include "bgfx_glue/modern_window.h"
#ifdef __linux__
#include "linux/native_window.h"
#endif
#include "gsys/gsys.h"

#define g_hMainWnd RE_GLOBAL(0x005FB848, HWND P32)

// Last in the device list is what the game takes when the registry names none of them.
static const struct Api {
    const char * P32 name, * P32 option;
    bgfx_renderer_type_t type;
    const u8 * P32 vs, * P32 fs, * P32 fsScene, * P32 fsPost, * P32 fsDepth, * P32 vsSun, * P32 fsSun;
    u32 vsSize, fsSize, fsSceneSize, fsPostSize, fsDepthSize, vsSunSize, fsSunSize;
} s_apis[] = {
#define API(name, option, type, s) {name, option, type, vs_game_##s, fs_game_##s, fs_scene_##s, fs_post_##s, \
    fs_depth_##s, vs_sun_##s, fs_sun_##s, sizeof(vs_game_##s), sizeof(fs_game_##s), sizeof(fs_scene_##s), sizeof(fs_post_##s), \
    sizeof(fs_depth_##s), sizeof(vs_sun_##s), sizeof(fs_sun_##s)}
    API("OpenGL", "opengl", BGFX_RENDERER_TYPE_OPENGL, gl),
    API("Vulkan", "vulkan", BGFX_RENDERER_TYPE_VULKAN, vk),
#ifdef _WIN32
    API("Direct3D 12", "d3d12", BGFX_RENDERER_TYPE_DIRECT3D12, dx12),
    API("Direct3D 11", "d3d11", BGFX_RENDERER_TYPE_DIRECT3D11, dx11),
#endif
};
enum { API_COUNT = sizeof s_apis / sizeof *s_apis };

// In this order each time, so that a view sees what the ones before it drew.
// VIEW_MASK, VIEW_BLUR_H, VIEW_BLUR_V and VIEW_SHADE put the sun shadows on the 3D picture (fs_scene.sc).
// VIEW_SUN and the ones after it draw the shadow map's squares.
enum { VIEW_CLEAR0, VIEW_CLEAR1, VIEW_SUN, VIEW_SCENE = VIEW_SUN + MODERN_SUN_TILES, VIEW_MASK, VIEW_BLUR_H, VIEW_BLUR_V, VIEW_SHADE, VIEW_SOFT, VIEW_SHRINK, VIEW_READ,
       VIEW_WINDOW };

static struct { s16 width, height, top, bottom; u32 bpp, vsync; } s_mode;   // as the game asked
static s32 s_w, s_h;                      // real size of the pictures
static u8 s_samples;                      // and their antialiasing, as chosen
static u8 s_msaa;                         // what the card does of it

// render thread only
static bgfx_vertex_layout_t s_layout;
static bgfx_program_handle_t s_program, s_programScene, s_programPost;
static bgfx_program_handle_t s_programDepth;   // fs_depth.sc: the depth pre-pass of the ray-traced 3D picture   // fs_game, fs_scene, fs_post
static bgfx_uniform_handle_t s_uPost, s_uMask, s_uLens;
static bgfx_uniform_handle_t s_uScreen, s_uEnv, s_uFog, s_uTexture, s_uClip, s_uPixelY, s_uFogZ, s_uLights, s_uLightMode;
static bgfx_texture_handle_t s_lightTex;  // modern_exec.c's rows of lights (light_PackForGpu), RGBA32F
static u8 s_lightMode;                    // MODERN_LIGHT_* of the frame being drawn
static bgfx_uniform_handle_t s_uRt, s_uShadow, s_uSun;
static bgfx_texture_handle_t s_rtTex;     // modern_rt.c's hierarchy, RGBA32F
static ModernRt s_rt;                     // of the frame being drawn; texels NULL: no shadows
static bgfx_uniform_handle_t s_uHeights, s_uWorld, s_uHeightMap, s_uHeightSize;
static bgfx_texture_handle_t s_heightTex;  // the level's heights (ModernRt.heights), R32F; 1 x 1 before there are any
static u32 s_heightVersion;
static bgfx_uniform_handle_t s_uHeightTop;   // u_heightTop: x the greatest of the heights, y the least; z 1: s_shadeTex holds
static bgfx_texture_handle_t s_shadeTex;     // how high the ground's shadows reach (ModernRt.shade), RG32F
static bgfx_uniform_handle_t s_uShade;
static u32 s_shadeVersion;
// Lighting "dynamic": the shadow map, RG32F (raytrace.sh's s_sunMap), made when it is first needed, and its triangles
static bgfx_program_handle_t s_programSun;
static bgfx_vertex_layout_t s_sunLayout;
static bgfx_texture_handle_t s_sunTex;
static bgfx_frame_buffer_handle_t s_sunTarget;
static bgfx_dynamic_vertex_buffer_handle_t s_sunVerts;
static int s_haveSunMap;
static bgfx_uniform_handle_t s_uSunMap, s_uSunMapSet, s_uSunAxes, s_uSunTiles, s_uSunTile, s_uSunDepth;
static f32 s_heightMax, s_heightMin;
static bgfx_texture_handle_t s_color[2], s_depth;
static bgfx_texture_handle_t s_mask, s_blurTex[2];   // the shadows' darkness (fs_scene.sc), blurred across and down
static bgfx_frame_buffer_handle_t s_blur[2];
// A copy of s_mask, for VIEW_SHADE: it draws into the target that s_mask belongs to, and cannot read s_mask itself.
static bgfx_texture_handle_t s_maskCopyTex;
static bgfx_frame_buffer_handle_t s_maskCopy;
static u16 s_blurW, s_blurH;
static bgfx_frame_buffer_handle_t s_target[2];
static bgfx_texture_handle_t s_white, s_softTex, s_smallTex, s_readTex;
static bgfx_frame_buffer_handle_t s_small;
static u16 s_softTexW, s_softTexH, s_smallW, s_smallH;
static int s_front;                       // index of the front picture
static int s_haveTargets;
static u32 s_windowW, s_windowH, s_reset;
static DWORD s_shown;                     // when the window last got a picture
static int s_owed;                        // it has not got the newest one
static bgfx_swap_chain_t s_chain;
#if defined RE_ENHANCEMENTS && defined MODERN_HAS_WINDOWED && defined _WIN32
#define MODERN_EXCLUSIVE
static int s_exclusive;                   // exclusive full screen was asked for, and not yet given back
int* re_bgfx_exclusive(void);             // third_party/patches/bgfx-exclusive.patch: 1 it is, 0 not, -1 not done yet
#endif
static f32 s_depthScale, s_depthOffset;
static int s_bottomUp;                    // OpenGL: pictures start at the bottom row

// the 2D shell's picture
static u8 * P32 s_soft, * P32 s_backCopy;
static u32 s_softW, s_softH, s_softBpp;   // 16: 565, 32: xRGB
static int s_stale;                       // the front picture is newer than s_soft
static int s_lockedBack;

// ---- render thread ----

static HANDLE P32 s_thread, s_mutex, s_go, s_done;
static void (* P32 s_job)(void*);
static void* P32 s_jobArg;
static int s_up;
static int s_busy;                        // a job is under way; guarded by s_mutex

static u32 Frame(int show);

static DWORD WINAPI RenderThread(LPVOID unused)
{
    (void)unused;
    for (;;) {
        // The menus only draw when something changes, and a picture can get lost on its way to the screen (seen when the last
        // ones of a burst never arrived: half a menu until the mouse moved). So the newest one is shown again and again.
        if (WaitForSingleObject(s_go, s_owed ? 5 : 100) == WAIT_TIMEOUT) {
            if (s_haveTargets)
                Frame(1);
            continue;
        }
        if (!s_job)
            return 0;
        s_job(s_jobArg);
        SetEvent(s_done);
    }
}

// The window thread must answer messages that the graphics driver sends it meanwhile.
static void WaitAnswering(HANDLE P32 h)
{
    MSG msg;
    while (MsgWaitForMultipleObjects(1, &h, FALSE, INFINITE, QS_SENDMESSAGE) == WAIT_OBJECT_0 + 1)
        PeekMessageA(&msg, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
}

static void Call(void (*job)(void*), void* arg)
{
    WaitAnswering(s_mutex);
    s_busy = 1;
    s_job = job;
    s_jobArg = arg;
    SetEvent(s_go);
    WaitAnswering(s_done);
    s_busy = 0;
    ReleaseMutex(s_mutex);
}

// ---- drawing pictures ----

// RE_RT_DEBUG: the 3D picture coloured by how it is lit (game_fs.sh).
// 1 lit by whom, 2 the same without terrain, 3 shadow / turned away / AO, 4 the shadows' darkness alone. -1: not read yet.
volatile int modern_rtDebug = -1;

static void SetUniforms(f32 w, f32 h, const f32 env[4], u32 fog, const ModernDraw* d)
{
    const f32 clip[4] = {d ? d->pixel[0] : 0, d ? d->pixel[1] : 0, 0, d ? d->clipSpace : 0};
    const f32 pixelY[4] = {d ? d->pixel[2] : 0, d ? d->pixel[3] : 0, 0, 0};
    const f32 fogZ[4] = {d ? d->fogZ[0] : 0, d ? d->fogZ[1] : 0, d ? d->fogZ[2] : 0, d ? d->fogZ[3] : 0};
    if (modern_rtDebug < 0)
        modern_rtDebug = getenv("RE_RT_DEBUG") ? atoi(getenv("RE_RT_DEBUG")) : 0;
    const int debug = modern_rtDebug;
    const f32 lightMode[4] = {s_lightMode, (f32)debug, 0, 0};
    bgfx_set_uniform(s_uLightMode, lightMode, 1);
    bgfx_set_texture(1, s_uLights, s_lightTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
    int group = d && (d->shadowed & 0x3f) && s_rt.texels ? (d->shadowed & 0x3f) - 1 : -1;
    if (group >= 0 && !s_rt.lit[group])
        group = -1;
    const s32 root = group >= 0 ? s_rt.root[group] : -1;
    const f32 shadow[4] = {group >= 0 ? 1.0f : 0.0f, (f32)s_rt.triBase, (f32)root, !d ? 0.0f : d->shadowed & 0x80 ? 1.0f : d->shadowed & MODERN_LAYER || !(d->state & BGFX_STATE_BLEND_MASK) ? 0.25f : 0.0f};
    const f32 sun[4] = {group >= 0 ? s_rt.toSun[group][0] : 0, group >= 0 ? s_rt.toSun[group][1] : 0,
                        group >= 0 ? s_rt.toSun[group][2] : 0,
                        group >= 0 && s_rt.dark[group] > 0.0f ? -s_rt.dark[group] : s_rt.terrainLum};
    const int heights = group >= 0 && s_rt.heightfield[group];
    static const f32 none[12] = {0};
    bgfx_set_uniform(s_uWorld, heights ? s_rt.toWorld[group] : none, 3);
    const f32 hmap[4] = {s_rt.heightMinX, s_rt.heightMinZ, heights ? 1.0f : 0.0f, heights ? s_rt.up[group] : 1.0f};
    const f32 hsize[4] = {(f32)s_rt.heightW, (f32)s_rt.heightH, 2.0f, group >= 0 ? s_rt.reach[group] : 0.0f};
    bgfx_set_uniform(s_uHeightMap, hmap, 1);
    bgfx_set_uniform(s_uHeightSize, hsize, 1);
    const f32 htop[4] = {s_heightMax, s_heightMin, heights && s_rt.shade && s_rt.shaded[group] ? 1.0f : 0.0f, 0.0f};
    bgfx_set_uniform(s_uHeightTop, htop, 1);
    bgfx_set_texture(3, s_uHeights, s_heightTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    bgfx_set_texture(5, s_uShade, s_shadeTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
    const int sunMap = s_haveSunMap && group >= 0 && group == s_rt.sunGroup;
    const f32 sunSet[4] = {sunMap ? 1.0f : 0.0f, (f32)MODERN_SUN_TILE, 0.0f, 0.0f};
    bgfx_set_uniform(s_uSunMapSet, sunSet, 1);
    if (sunMap) {
        bgfx_set_uniform(s_uSunAxes, s_rt.sunAxes, 3);
        bgfx_set_uniform(s_uSunTiles, s_rt.sunTiles, MODERN_SUN_TILES);
    }
    bgfx_set_texture(6, s_uSunMap, sunMap ? s_sunTex : s_white, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
    bgfx_set_uniform(s_uShadow, shadow, 1);
    bgfx_set_uniform(s_uSun, sun, 1);
    bgfx_set_texture(2, s_uRt, s_rtTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
    bgfx_set_uniform(s_uClip, clip, 1);
    bgfx_set_uniform(s_uPixelY, pixelY, 1);
    bgfx_set_uniform(s_uFogZ, fogZ, 1);
    const f32 screen[4] = {2.0f / w, 2.0f / h, s_depthScale, s_depthOffset};
    const f32 fogColor[4] = {(f32)(fog & 0xff) / 255.0f, (f32)(fog >> 8 & 0xff) / 255.0f, (f32)(fog >> 16 & 0xff) / 255.0f, 1};
    bgfx_set_uniform(s_uScreen, screen, 1);
    bgfx_set_uniform(s_uEnv, env, 1);
    bgfx_set_uniform(s_uFog, fogColor, 1);
}

static void SetView(u16 view, bgfx_frame_buffer_handle_t target, u32 w, u32 h)
{
    bgfx_set_view_mode(view, BGFX_VIEW_MODE_SEQUENTIAL);
    bgfx_set_view_frame_buffer(view, target);
    bgfx_set_view_rect(view, 0, 0, (u16)w, (u16)h, 0, 1);
    bgfx_set_view_clear(view, BGFX_CLEAR_NONE, 0, 1.0f, 0);
}

// One texture over the rectangle x, y, w, h of a view of viewW x viewH, with a program and states of its own.
static void DrawQuad(u16 view, u32 viewW, u32 viewH, s32 x, s32 y, s32 w, s32 h, bgfx_texture_handle_t tex, int rendered,
                     bgfx_program_handle_t program, u64 state, u32 rgba)
{
    static const f32 env[4] = {1, 0, 0, 0};
    static const u8 corner[6] = {0, 1, 2, 1, 3, 2};
    bgfx_transient_vertex_buffer_t vb;
    bgfx_alloc_transient_vertex_buffer(&vb, 6, &s_layout);
    ModernVert* v = (ModernVert*)vb.data;
    memset(v, 0, 6 * sizeof *v);
    for (int i = 0; i < 6; i++) {
        const int right = corner[i] & 1, low = corner[i] >> 1;
        v[i].tl.x = (f32)(x + (right ? w : 0));
        v[i].tl.y = (f32)(y + (low ? h : 0));
        v[i].tl.z = 0.0f;
        v[i].tl.rhw = 1.0f;
        v[i].tl.color = v[i].tl.specular = 0xffffffffu;
        v[i].tl.tu = (f32)right;
        v[i].tl.tv = (f32)((rendered && s_bottomUp) ? !low : low);
        v[i].row = -1.0f;
    }
    bgfx_set_transient_vertex_buffer(0, &vb, 0, 6);
    SetUniforms((f32)viewW, (f32)viewH, env, 0, NULL);
    bgfx_set_texture(0, s_uTexture, tex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    bgfx_set_state(state, rgba);
    bgfx_submit(view, program, 0, BGFX_DISCARD_ALL);
}

// The gamma of the video page (hal_SetGamma), as an exponent of the window's picture: 1.3, the game's default, leaves it as
// it is (Direct3D 7's ramp, (i/255)^(1/gamma), made it brighter already at the default).
static volatile f32 s_gammaPower = 1.0f;

u8 modern_SetGamma(f32 gamma)
{
    s_gammaPower = gamma > 0.05f ? 1.3f / gamma : 1.0f;
    return 1;
}

// One texture over the rectangle x, y, w, h of a view of viewW x viewH.
static void DrawPicture(u16 view, u32 viewW, u32 viewH, s32 x, s32 y, s32 w, s32 h, bgfx_texture_handle_t tex, int rendered)
{
    DrawQuad(view, viewW, viewH, x, y, w, h, tex, rendered, s_program,
             BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_ALWAYS, 0);
}

// The blend of a second render target with BGFX_STATE_BLEND_INDEPENDENT (bgfx's renderers: source, destination, each a
// BGFX_STATE_BLEND_* >> BGFX_STATE_BLEND_SHIFT).
#define RT1_BLEND(src, dst) ((u32)((src) >> BGFX_STATE_BLEND_SHIFT) | (u32)((dst) >> BGFX_STATE_BLEND_SHIFT) << 4)

// The sun shadows on the 3D picture: their darkness copied, with the ambient occlusion added (s_rt.ao), blurred across
// into s_blur[0], down into s_blur[1], at half the size, and the picture multiplied with what is left of the light
// (fs_post.sc).
static void Shade(bgfx_frame_buffer_handle_t target)
{
    const f32 reach = s_h > 320 ? (f32)s_h / 320.0f : 1.0f;   // pixels between the taps: the same blur at any size
    const u64 write = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_ALWAYS;
    SetView(VIEW_MASK, s_maskCopy, (u32)s_w, (u32)s_h);
    const f32 copy[4] = {s_rt.ao ? 3.0f + (f32)s_rt.ao : 3.0f, 1.0f / (f32)s_w, 1.0f / (f32)s_h, 0};   // 4 SSAO, 5 HBAO, 6 GTAO
    bgfx_set_uniform(s_uPost, copy, 1);
    // fs_post.sc reads the picture's texels: on OpenGL the rows go up from the bottom.
    const f32 lens[4] = {s_rt.lens[0], s_rt.lens[1], s_bottomUp ? -s_rt.lens[2] : s_rt.lens[2],
                         s_bottomUp ? (f32)s_h - s_rt.lens[3] : s_rt.lens[3]};
    bgfx_set_uniform(s_uLens, lens, 1);
    DrawQuad(VIEW_MASK, (u32)s_w, (u32)s_h, 0, 0, s_w, s_h, s_mask, 1, s_programPost, write, 0);
    SetView(VIEW_BLUR_H, s_blur[0], s_blurW, s_blurH);
    const f32 across[4] = {1, reach / (f32)s_w, 0, 0};
    bgfx_set_uniform(s_uPost, across, 1);
    DrawQuad(VIEW_BLUR_H, s_blurW, s_blurH, 0, 0, s_blurW, s_blurH, s_maskCopyTex, 1, s_programPost, write, 0);
    SetView(VIEW_BLUR_V, s_blur[1], s_blurW, s_blurH);
    const f32 down[4] = {1, 0, reach / (f32)s_h, 0};
    bgfx_set_uniform(s_uPost, down, 1);
    DrawQuad(VIEW_BLUR_V, s_blurW, s_blurH, 0, 0, s_blurW, s_blurH, s_blurTex[0], 1, s_programPost, write, 0);
    SetView(VIEW_SHADE, target, (u32)s_w, (u32)s_h);
    const f32 shade[4] = {2, 1.0f / (f32)s_blurW, 1.0f / (f32)s_blurH, 0};   // and a texel of the blurred picture
    bgfx_set_uniform(s_uPost, shade, 1);
    bgfx_set_texture(4, s_uMask, s_maskCopyTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);   // depth-aware upsampling; stage 4: SetUniforms binds the others up to 6
    DrawQuad(VIEW_SHADE, (u32)s_w, (u32)s_h, 0, 0, s_w, s_h, s_blurTex[1], 1, s_programPost,
             BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_ALWAYS | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ZERO) |
                 BGFX_STATE_BLEND_INDEPENDENT,
             RT1_BLEND(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ONE));
}

// The wait for the vertical blank is the graphics API's, so that no picture is torn. Anisotropic filtering only matters for
// textures that ask for it.
static u32 ResetFlags(void)
{
    return BGFX_RESET_MAXANISOTROPY | (s_mode.vsync ? BGFX_RESET_VSYNC : 0);
}

#ifdef MODERN_EXCLUSIVE
static void SetExclusive(int on, u32 w, u32 h)
{
    s_exclusive = on;
    s_chain.width = s_windowW = w;
    s_chain.height = s_windowH = h;
    s_chain.flags = on ? s_chain.flags | BGFX_SWAP_CHAIN_FULLSCREEN : s_chain.flags & ~BGFX_SWAP_CHAIN_FULLSCREEN;
    s_reset = ResetFlags();
    *re_bgfx_exclusive() = -1;
    if (on)
        windowed_ExclusiveState(1);       // before: the window gets messages from the change
    bgfx_reset(s_reset, &s_chain);
    bgfx_frame(0);
    if (!on) {
        windowed_ExclusiveState(0);
        re_Log("modern: exclusive full screen left\n");
    } else if (*re_bgfx_exclusive() == 0) {
        windowed_ExclusiveState(-1);      // the next Frame goes back
        re_Log("modern: exclusive full screen %ux%u refused\n", w, h);
    } else {
        re_Log("modern: exclusive full screen %ux%u\n", w, h);
    }
}
#endif

// Everything submitted since the last time, then, if show, the front picture to the window.
static u32 Frame(int show)
{
    if (!show)
        return bgfx_frame(0);
    s_owed = 0;
    static const bgfx_frame_buffer_handle_t window = {UINT16_MAX};
    RECT client = {0, 0, 0, 0};
    GetClientRect(g_hMainWnd, &client);
#ifdef MODERN_EXCLUSIVE
    u32 w = s_windowW, h = s_windowH;
    const int exclusive = windowed_Exclusive(&w, &h);
    if (exclusive != s_exclusive || (exclusive && (w != s_windowW || h != s_windowH)))
        SetExclusive(exclusive, w, h);    // also while minimized
    if (s_exclusive) {                    // the window may follow a moment later
        client.right = (LONG)s_windowW;
        client.bottom = (LONG)s_windowH;
    }
#endif
    if (client.right > 0 && client.bottom > 0) {
        if ((u32)client.right != s_windowW || (u32)client.bottom != s_windowH ||
            ResetFlags() != s_reset) {
            s_chain.width = s_windowW = (u32)client.right;
            s_chain.height = s_windowH = (u32)client.bottom;
            s_reset = ResetFlags();
            bgfx_reset(s_reset, &s_chain);
            re_Log("modern: window %ux%u, V-Sync %s\n", s_windowW, s_windowH, s_mode.vsync ? "on" : "off");
        }
        SetView(VIEW_WINDOW, window, s_windowW, s_windowH);
        bgfx_set_view_clear(VIEW_WINDOW, BGFX_CLEAR_COLOR, 0x000000ff, 1.0f, 0);
        bgfx_touch(VIEW_WINDOW);
        if (s_haveTargets) {
            s32 x, y, w, h;
            windowed_FitPicture((s32)s_windowW, (s32)s_windowH, s_w, s_h, &x, &y, &w, &h);
            const f32 power = s_gammaPower;
            if (power > 0.999f && power < 1.001f) {
                DrawPicture(VIEW_WINDOW, s_windowW, s_windowH, x, y, w, h, s_color[s_front], 1);
            } else {                      // fs_post.sc: the picture ^ power
                const f32 post[4] = {7, power, 0, 0};
                bgfx_set_uniform(s_uPost, post, 1);
                DrawQuad(VIEW_WINDOW, s_windowW, s_windowH, x, y, w, h, s_color[s_front], 1, s_programPost,
                         BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_ALWAYS, 0);
            }
        }
    }
    const u32 n = bgfx_frame(0);
    s_shown = GetTickCount();
    {   // for RE_RT_STATS (modern_exec.c): the GPU's and this thread's time of the frame bgfx last finished
        extern volatile f32 modern_gpuMs, modern_frameMs;
        const bgfx_stats_t* st = bgfx_get_stats();
        if (st && st->gpuTimerFreq > 0)
            modern_gpuMs = (f32)((double)(st->gpuTimeEnd - st->gpuTimeBegin) * 1000.0 / (double)st->gpuTimerFreq);
        if (st && st->cpuTimerFreq > 0)
            modern_frameMs = (f32)((double)st->cpuTimeFrame * 1000.0 / (double)st->cpuTimerFreq);
    }
    return n;
}

// The shadow map of the frame (lighting "dynamic"): the triangles of modern_RtSunMap, once into each square.
static void SunMap(void)
{
    if (s_rt.sunGroup < 0 || !s_rt.sunVertCount)
        return;
    if (!s_haveSunMap) {
        const u16 side = MODERN_SUN_TILE * 2;
        s_sunTex = bgfx_create_texture_2d(side, side, false, 1, BGFX_TEXTURE_FORMAT_RG32F,
                                          BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP, NULL, 0);
        const bgfx_texture_handle_t both[2] = {
            s_sunTex, bgfx_create_texture_2d(side, side, false, 1, BGFX_TEXTURE_FORMAT_D32F, BGFX_TEXTURE_RT_WRITE_ONLY, NULL, 0)};
        s_sunTarget = bgfx_create_frame_buffer_from_handles(2, both, true);
        s_sunVerts = bgfx_create_dynamic_vertex_buffer(0x8000, &s_sunLayout, BGFX_BUFFER_ALLOW_RESIZE);
        s_haveSunMap = 1;
    }
    bgfx_update_dynamic_vertex_buffer(s_sunVerts, 0, bgfx_copy(s_rt.sunVerts, s_rt.sunVertCount * 16));
    const f32 depth[4] = {s_rt.sunDepth[1], 1.0f / (s_rt.sunDepth[1] - s_rt.sunDepth[0]), s_depthScale, s_depthOffset};
    for (int i = 0; i < MODERN_SUN_TILES; i++) {
        const u16 view = (u16)(VIEW_SUN + i);
        const f32* t = s_rt.sunTiles[i];
        const f32 tile[4] = {t[0], t[1], 1.0f / t[2], s_bottomUp ? 1.0f : -1.0f};
        const int row = s_bottomUp ? 1 - i / 2 : i / 2;   // raytrace.sh counts the rows as they lie in the texture
        SetView(view, s_sunTarget, 0, 0);
        bgfx_set_view_rect(view, (u16)(i % 2 * MODERN_SUN_TILE), (u16)(row * MODERN_SUN_TILE), MODERN_SUN_TILE, MODERN_SUN_TILE, 0, 1);
        bgfx_set_view_clear(view, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
        bgfx_set_uniform(s_uSunAxes, s_rt.sunAxes, 3);
        bgfx_set_uniform(s_uSunTile, tile, 1);
        bgfx_set_uniform(s_uSunDepth, depth, 1);
        bgfx_set_dynamic_vertex_buffer(0, s_sunVerts, 0, s_rt.sunVertCount);
        bgfx_set_state(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS, 0);
        bgfx_submit(view, s_programSun, 0, BGFX_DISCARD_ALL);
    }
}

// ---- jobs ----

typedef struct InitJob { u32 api; int ok; } InitJob;

static int StartApi(const struct Api* api)
{
    RECT client = {0, 0, 0, 0};
    GetClientRect(g_hMainWnd, &client);
    bgfx_init_t init;
    bgfx_init_ctor(&init);
    init.type = api->type;
    init.fallback = false;
    init.reset = s_reset = ResetFlags();
#ifdef __linux__
    init.platformData.type = linux_NativeWindow(&init.swapChain.ndt, &init.swapChain.nwh) ?
        BGFX_NATIVE_WINDOW_HANDLE_TYPE_WAYLAND : BGFX_NATIVE_WINDOW_HANDLE_TYPE_DEFAULT;
#else
    init.swapChain.nwh = g_hMainWnd;
#endif
    init.swapChain.width = client.right > 0 ? (u32)client.right : 640;
    init.swapChain.height = client.bottom > 0 ? (u32)client.bottom : 480;
    s_chain = init.swapChain;
    s_windowW = s_chain.width;
    s_windowH = s_chain.height;
    if (!bgfx_init(&init)) {
        re_Log("modern: %s could not be started\n", api->name);
        return 0;
    }
    const bgfx_caps_t* caps = bgfx_get_caps();
    s_depthScale = caps->homogeneousDepth ? 2.0f : 1.0f;
    s_depthOffset = caps->homogeneousDepth ? -1.0f : 0.0f;
    s_bottomUp = caps->originBottomLeft;
    bgfx_vertex_layout_begin(&s_layout, BGFX_RENDERER_TYPE_NOOP);   // ModernVert
    bgfx_vertex_layout_add(&s_layout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&s_layout, BGFX_ATTRIB_COLOR0, 4, BGFX_ATTRIB_TYPE_UINT8, true, false);
    bgfx_vertex_layout_add(&s_layout, BGFX_ATTRIB_COLOR1, 4, BGFX_ATTRIB_TYPE_UINT8, true, false);
    bgfx_vertex_layout_add(&s_layout, BGFX_ATTRIB_TEXCOORD0, 2, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&s_layout, BGFX_ATTRIB_TEXCOORD1, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&s_layout, BGFX_ATTRIB_TEXCOORD2, 3, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_add(&s_layout, BGFX_ATTRIB_TEXCOORD3, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&s_layout);
    s_program = bgfx_create_program(bgfx_create_shader(bgfx_copy(api->vs, api->vsSize)),
                                    bgfx_create_shader(bgfx_copy(api->fs, api->fsSize)), true);
    s_programScene = bgfx_create_program(bgfx_create_shader(bgfx_copy(api->vs, api->vsSize)),
                                         bgfx_create_shader(bgfx_copy(api->fsScene, api->fsSceneSize)), true);
    s_programPost = bgfx_create_program(bgfx_create_shader(bgfx_copy(api->vs, api->vsSize)),
                                        bgfx_create_shader(bgfx_copy(api->fsPost, api->fsPostSize)), true);
    s_programDepth = bgfx_create_program(bgfx_create_shader(bgfx_copy(api->vs, api->vsSize)),
                                         bgfx_create_shader(bgfx_copy(api->fsDepth, api->fsDepthSize)), true);
    bgfx_vertex_layout_begin(&s_sunLayout, BGFX_RENDERER_TYPE_NOOP);
    bgfx_vertex_layout_add(&s_sunLayout, BGFX_ATTRIB_POSITION, 4, BGFX_ATTRIB_TYPE_FLOAT, false, false);
    bgfx_vertex_layout_end(&s_sunLayout);
    s_programSun = bgfx_create_program(bgfx_create_shader(bgfx_copy(api->vsSun, api->vsSunSize)),
                                       bgfx_create_shader(bgfx_copy(api->fsSun, api->fsSunSize)), true);
    s_haveSunMap = 0;
    s_uSunMap = bgfx_create_uniform("s_sunMap", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    s_uSunMapSet = bgfx_create_uniform("u_sunMap", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uSunAxes = bgfx_create_uniform("u_sunAxes", BGFX_UNIFORM_TYPE_VEC4, 3);
    s_uSunTiles = bgfx_create_uniform("u_sunTiles", BGFX_UNIFORM_TYPE_VEC4, MODERN_SUN_TILES);
    s_uSunTile = bgfx_create_uniform("u_sunTile", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uSunDepth = bgfx_create_uniform("u_sunDepth", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uPost = bgfx_create_uniform("u_post", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uLens = bgfx_create_uniform("u_lens", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uMask = bgfx_create_uniform("s_mask", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    s_uScreen = bgfx_create_uniform("u_screen", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uEnv = bgfx_create_uniform("u_env", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uFog = bgfx_create_uniform("u_fogColor", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uClip = bgfx_create_uniform("u_clip", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uPixelY = bgfx_create_uniform("u_pixelY", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uFogZ = bgfx_create_uniform("u_fogZ", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uLights = bgfx_create_uniform("s_lights", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    s_uLightMode = bgfx_create_uniform("u_lightMode", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_lightTex = bgfx_create_texture_2d(LIGHT_GPU_TEXELS, MODERN_LIGHT_ROWS, false, 1, BGFX_TEXTURE_FORMAT_RGBA32F,
                                        BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP, NULL, 0);
    s_uRt = bgfx_create_uniform("s_rt", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    s_uShadow = bgfx_create_uniform("u_shadow", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uSun = bgfx_create_uniform("u_sun", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uHeights = bgfx_create_uniform("s_heights", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    s_uWorld = bgfx_create_uniform("u_world", BGFX_UNIFORM_TYPE_VEC4, 3);
    s_uHeightMap = bgfx_create_uniform("u_heightMap", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uHeightSize = bgfx_create_uniform("u_heightSize", BGFX_UNIFORM_TYPE_VEC4, 1);
    s_uHeightTop = bgfx_create_uniform("u_heightTop", BGFX_UNIFORM_TYPE_VEC4, 1);
    static const f32 flat = 0.0f;
    s_heightTex = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_R32F, 0, bgfx_copy(&flat, 4), 0);
    s_heightVersion = 0;
    s_uShade = bgfx_create_uniform("s_shade", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    static const f32 noShade[2] = {0.0f, 0.0f};
    s_shadeTex = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_RG32F, 0, bgfx_copy(noShade, 8), 0);
    s_shadeVersion = 0;
    s_rtTex = bgfx_create_texture_2d(MODERN_RT_WIDTH, MODERN_RT_TEXELS / MODERN_RT_WIDTH, false, 1, BGFX_TEXTURE_FORMAT_RGBA32F,
                                     BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP, NULL, 0);
    s_uTexture = bgfx_create_uniform("s_texture", BGFX_UNIFORM_TYPE_SAMPLER, 1);
    s_white = bgfx_create_texture_2d(1, 1, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, 0, bgfx_copy("\xff\xff\xff\xff", 4), 0);
    s_haveTargets = 0;
    s_softTexW = s_smallW = 0;
    re_Log("modern: %s on adapter %04x:%04x\n", bgfx_get_renderer_name(bgfx_get_renderer_type()), caps->vendorId,
           caps->deviceId);
    return 1;
}

static void InitJobFn(void* arg)
{
    InitJob* j = arg;
    if (j->ok)
        bgfx_render_frame(-1);            // before the first init: no second render thread
    j->ok = StartApi(&s_apis[j->api]);
    for (int i = API_COUNT - 1; i >= 0 && !j->ok; i--)
        if ((u32)i != j->api)
            j->ok = StartApi(&s_apis[i]);
#ifdef MODERN_EXCLUSIVE
    const bgfx_renderer_type_t type = bgfx_get_renderer_type();
    s_exclusive = 0;
    windowed_AllowExclusive(j->ok && (type == BGFX_RENDERER_TYPE_DIRECT3D11 || type == BGFX_RENDERER_TYPE_DIRECT3D12));
#endif
}

static void FreeTargets(void)
{
    if (!s_haveTargets)
        return;
    bgfx_destroy_frame_buffer(s_target[0]);
    bgfx_destroy_frame_buffer(s_target[1]);
    bgfx_destroy_texture(s_color[0]);
    bgfx_destroy_texture(s_color[1]);
    bgfx_destroy_texture(s_depth);
    bgfx_destroy_texture(s_mask);
    bgfx_destroy_frame_buffer(s_maskCopy);
    bgfx_destroy_texture(s_maskCopyTex);
    for (int i = 0; i < 2; i++) {
        bgfx_destroy_frame_buffer(s_blur[i]);
        bgfx_destroy_texture(s_blurTex[i]);
    }
    s_haveTargets = 0;
}

static void ResizeJob(void* arg)          // both pictures, black
{
    (void)arg;
    FreeTargets();
    const u16 w = (u16)s_w, h = (u16)s_h;
    // the most samples up to the wanted number that the card has for both; bgfx makes the plain picture from them
    static const struct { u8 samples; u64 flag; } tries[] = {
        {8, BGFX_TEXTURE_RT_MSAA_X8}, {4, BGFX_TEXTURE_RT_MSAA_X4}, {2, BGFX_TEXTURE_RT_MSAA_X2}};
    static const bgfx_texture_format_t depths[] = {BGFX_TEXTURE_FORMAT_D32F, BGFX_TEXTURE_FORMAT_D24S8, BGFX_TEXTURE_FORMAT_D16};
    u64 aa = BGFX_TEXTURE_RT;
    bgfx_texture_format_t depth = BGFX_TEXTURE_FORMAT_D32F;
    s_msaa = 0;
    for (u32 t = 0; t < 3 && !s_msaa; t++)
        for (u32 d = 0; d < 3 && !s_msaa; d++)
            if (tries[t].samples <= s_samples &&
                bgfx_is_texture_valid(0, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, tries[t].flag) &&
                bgfx_is_texture_valid(0, false, 1, depths[d], tries[t].flag | BGFX_TEXTURE_RT_WRITE_ONLY)) {
                s_msaa = tries[t].samples;
                aa = tries[t].flag;
                depth = depths[d];
            }
    if (s_msaa != s_samples)
        re_Log("modern: antialiasing %d, this card has no %d\n", s_msaa, s_samples);
    const u64 rt = aa | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    s_depth = bgfx_create_texture_2d(w, h, false, 1, depth, aa | BGFX_TEXTURE_RT_WRITE_ONLY, NULL, 0);
    s_mask = bgfx_create_texture_2d(w, h, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, rt, NULL, 0);
    s_maskCopyTex = bgfx_create_texture_2d(w, h, false, 1, BGFX_TEXTURE_FORMAT_RGBA8,
                                           BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
    s_maskCopy = bgfx_create_frame_buffer_from_handles(1, &s_maskCopyTex, false);
    s_blurW = (u16)(w > 1 ? w / 2 : 1);
    s_blurH = (u16)(h > 1 ? h / 2 : 1);
    for (int i = 0; i < 2; i++) {
        s_blurTex[i] = bgfx_create_texture_2d(s_blurW, s_blurH, false, 1, BGFX_TEXTURE_FORMAT_RGBA8,
                                              BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL, 0);
        s_blur[i] = bgfx_create_frame_buffer_from_handles(1, &s_blurTex[i], false);
    }
    for (int i = 0; i < 2; i++) {
        s_color[i] = bgfx_create_texture_2d(w, h, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, rt, NULL, 0);
        const bgfx_texture_handle_t all[3] = {s_color[i], s_mask, s_depth};
        s_target[i] = bgfx_create_frame_buffer_from_handles(3, all, false);
        SetView((u16)(VIEW_CLEAR0 + i), s_target[i], w, h);
        bgfx_set_view_clear((u16)(VIEW_CLEAR0 + i), BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x000000ff, 1.0f, 0);
        bgfx_touch((u16)(VIEW_CLEAR0 + i));
    }
    s_front = 0;
    s_haveTargets = 1;
    Frame(0);
}

static void ShutdownJob(void* arg)
{
    (void)arg;
    modern_TexDestroyPending();
#ifdef MODERN_EXCLUSIVE
    windowed_AllowExclusive(0);
    if (s_exclusive)                      // Direct3D does not allow its end in this state
        SetExclusive(0, s_windowW, s_windowH);
#endif
    bgfx_shutdown();                      // frees what is left
    s_owed = 0;
    s_haveTargets = 0;
}

static void FrameJob(void* arg) { (void)arg; Frame(1); }

static void FlipJob(void* arg)
{
    (void)arg;
    s_front ^= 1;
    Frame(1);
}

typedef struct SubmitJob {
    const ModernVert* P32 verts;
    u32 vertCount;
    const ModernDraw* P32 draws;
    u32 drawCount;
    const f32* P32 lightRows;
    u32 lightRowCount;
    u8 lightMode;
    const ModernRt* P32 rt;
} SubmitJob;

// The depth pre-pass (SubmitJobFn): solid, writing and testing the depth as usual.
static int Prepassed(const ModernDraw* d)
{
    return !(d->state & BGFX_STATE_BLEND_MASK) && (d->state & BGFX_STATE_WRITE_Z) &&
           (d->state & BGFX_STATE_DEPTH_TEST_MASK) == BGFX_STATE_DEPTH_TEST_LEQUAL;
}

// A clear of the depth (modern_exec.c's Fill): what comes after it is not hidden by what came before.
static int DepthClear(const ModernDraw* d)
{
    return (d->state & BGFX_STATE_WRITE_Z) && (d->state & BGFX_STATE_DEPTH_TEST_MASK) == BGFX_STATE_DEPTH_TEST_ALWAYS;
}

// A solid polygon with a see-through texture: with antialiasing its edge is smoothed, too (coverage.sh).
static u64 Coverage(const ModernDraw* d)
{
    return s_msaa && d->dropAlpha0 && !(d->state & BGFX_STATE_BLEND_MASK) ? BGFX_STATE_BLEND_ALPHA_TO_COVERAGE : 0;
}

// One draw of the job with a program and states of its own (the pre-pass).
static void SubmitDraw(const ModernDraw* d, const bgfx_transient_vertex_buffer_t* vb, bgfx_program_handle_t program,
                       u64 state, u32 rt1Blend)
{
    bgfx_texture_handle_t tex = s_white;
    u32 sampler = BGFX_SAMPLER_POINT;
    if (d->texture != UINT16_MAX) {
        const u16 h = modern_TexBind(d->texture);
        if (h != UINT16_MAX) {
            tex.idx = h;
            sampler = d->sampler;
        }
    }
    const f32 env[4] = {d->colorSource, d->alphaSource, Coverage(d) ? 2.0f : d->dropAlpha0, d->fog};
    bgfx_set_transient_vertex_buffer(0, vb, d->first, d->count);
    SetUniforms((f32)s_w, (f32)s_h, env, d->fogColor, d);
    bgfx_set_texture(0, s_uTexture, tex, sampler);
    bgfx_set_scissor(d->scissor[0], d->scissor[1], d->scissor[2], d->scissor[3]);
    bgfx_set_state(state, rt1Blend);
    bgfx_submit(VIEW_SCENE, program, 0, BGFX_DISCARD_ALL);
}

static void SubmitJobFn(void* arg)        // into the back picture; bgfx runs it at the next Frame
{
    const SubmitJob* j = arg;
    modern_TexDestroyPending();
    if (!s_haveTargets || !j->vertCount)
        return;
    SetView(VIEW_SCENE, s_target[s_front ^ 1], (u32)s_w, (u32)s_h);
    s_lightMode = j->lightMode;
    s_rt = *j->rt;
    if (s_rt.heights && s_rt.heightVersion != s_heightVersion) {   // a level of its own
        s_heightVersion = s_rt.heightVersion;
        s_heightMax = -3.0e38f;   // a shadow ray above all of them, and rising, meets no more ground (raytrace.sh)
        s_heightMin = 3.0e38f;
        for (u32 i = 0; i < s_rt.heightW * s_rt.heightH; i++) {
            if (s_rt.heights[i] > s_heightMax)
                s_heightMax = s_rt.heights[i];
            if (s_rt.heights[i] < s_heightMin)
                s_heightMin = s_rt.heights[i];
        }
        bgfx_destroy_texture(s_heightTex);
        s_heightTex = bgfx_create_texture_2d((u16)s_rt.heightW, (u16)s_rt.heightH, false, 1, BGFX_TEXTURE_FORMAT_R32F, 0,
                                             bgfx_copy(s_rt.heights, s_rt.heightW * s_rt.heightH * 4), 0);
    }
    if (s_rt.shade && s_rt.shadeVersion != s_shadeVersion) {
        s_shadeVersion = s_rt.shadeVersion;
        bgfx_destroy_texture(s_shadeTex);
        s_shadeTex = bgfx_create_texture_2d((u16)s_rt.heightW, (u16)s_rt.heightH, false, 1, BGFX_TEXTURE_FORMAT_RG32F, 0,
                                            bgfx_copy(s_rt.shade, s_rt.heightW * s_rt.heightH * 8), 0);
    }
    if (s_rt.texels && s_rt.texelCount) {
        const u32 rows = (s_rt.texelCount + MODERN_RT_WIDTH - 1) / MODERN_RT_WIDTH;
        bgfx_update_texture_2d(s_rtTex, 0, 0, 0, 0, MODERN_RT_WIDTH, (u16)rows,
                               bgfx_copy(s_rt.texels, rows * MODERN_RT_WIDTH * 16), UINT16_MAX);
    }
    if (j->lightRowCount)
        bgfx_update_texture_2d(s_lightTex, 0, 0, 0, 0, LIGHT_GPU_TEXELS, (u16)j->lightRowCount,
                               bgfx_copy(j->lightRows, j->lightRowCount * LIGHT_GPU_TEXELS * 16), UINT16_MAX);
    SunMap();
    const int shade = s_rt.texels || s_rt.ao;   // the second picture is used: shadows, or the distances for the AO
    if (shade)   // no darkness from the frame before: the picture is not cleared each time
        DrawQuad(VIEW_SCENE, (u32)s_w, (u32)s_h, 0, 0, s_w, s_h, s_white, 0, s_programScene,
                 BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_ALWAYS |
                     BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ONE) | BGFX_STATE_BLEND_INDEPENDENT,
                 0);
    bgfx_transient_vertex_buffer_t vb;
    bgfx_alloc_transient_vertex_buffer(&vb, j->vertCount, &s_layout);
    const u32 have = vb.size / sizeof(ModernVert);
    memcpy(vb.data, j->verts, vb.size);
    // With ray-traced shadows each fragment is costly: the solid polygons go in first with their depth alone (fs_depth.sc),
    // then all as they came, so that only what is seen is shaded. In runs between the clears of the depth (a fill writing
    // it with no test), which the polygons before them must not see.
    const int prepass = s_rt.texels != NULL && modern_rtDebug != 2;   // RE_RT_DEBUG 2 drops the terrain it would hide
    u32 segment = 0;           // the first draw of the run; the pre-pass has drawn it up to segmentEnd
    u32 segmentEnd = 0;
    for (u32 i = 0; i < j->drawCount; i++) {
        const ModernDraw* d = &j->draws[i];
        if (d->first + d->count > have)
            break;
        if (prepass && i == segmentEnd && DepthClear(d))
            segmentEnd = i + 1;               // the clear first: the run's pre-pass comes after it
        else if (prepass && i == segmentEnd) {   // the next run: its solid polygons' depth
            segment = i;
            segmentEnd = i + 1;
            while (segmentEnd < j->drawCount && !DepthClear(&j->draws[segmentEnd]) &&
                   j->draws[segmentEnd].first + j->draws[segmentEnd].count <= have)
                segmentEnd++;
            for (u32 k = segment; k < segmentEnd; k++)
                if (Prepassed(&j->draws[k]))
                    SubmitDraw(&j->draws[k], &vb, s_programDepth,
                               (j->draws[k].state & ~(u64)(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A)) |
                                   (s_msaa ? BGFX_STATE_MSAA : 0) | Coverage(&j->draws[k]),
                               0);
        }
        bgfx_texture_handle_t tex = s_white;
        u32 sampler = BGFX_SAMPLER_POINT;
        if (d->texture != UINT16_MAX) {
            const u16 h = modern_TexBind(d->texture);
            if (h != UINT16_MAX) {
                tex.idx = h;
                sampler = d->sampler;
            }
        }
        const f32 env[4] = {d->colorSource, d->alphaSource, Coverage(d) ? 2.0f : d->dropAlpha0, d->fog};
        bgfx_set_transient_vertex_buffer(0, &vb, d->first, d->count);
        SetUniforms((f32)s_w, (f32)s_h, env, d->fogColor, d);
        bgfx_set_texture(0, s_uTexture, tex, sampler);
        bgfx_set_scissor(d->scissor[0], d->scissor[1], d->scissor[2], d->scissor[3]);
        // Blended, it takes its share of the shadows' darkness under it out (fs_scene.sc); a layer of the ground puts its
        // own there.
        const int blended = (d->state & BGFX_STATE_BLEND_MASK) != 0;
        bgfx_set_state(d->state | (s_msaa ? BGFX_STATE_MSAA : 0) | Coverage(d) | (blended ? BGFX_STATE_BLEND_INDEPENDENT : 0),
                       !blended ? 0 : d->shadowed & MODERN_LAYER
                           ? RT1_BLEND(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ZERO)
                           : RT1_BLEND(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_INV_SRC_ALPHA));
        bgfx_submit(VIEW_SCENE, s_programScene, 0, BGFX_DISCARD_ALL);
    }
    if (shade)
        Shade(s_target[s_front ^ 1]);
}

static void SoftToFront(void* arg)        // the shell's picture, as large as the front picture
{
    (void)arg;
    if (s_softTexW != s_softW || s_softTexH != s_softH) {
        if (s_softTexW)
            bgfx_destroy_texture(s_softTex);
        s_softTexW = (u16)s_softW;
        s_softTexH = (u16)s_softH;
        s_softTex = bgfx_create_texture_2d(s_softTexW, s_softTexH, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, 0, NULL, 0);
    }
    const u32 n = s_softW * s_softH;
    const bgfx_memory_t* mem = bgfx_alloc(n * 4);
    u32* out = (u32*)mem->data;
    if (s_softBpp == 16) {
        const u16* in = (const u16*)s_soft;
        for (u32 i = 0; i < n; i++) {
            const u32 r = in[i] >> 11, g = in[i] >> 5 & 0x3f, b = in[i] & 0x1f;
            out[i] = (r << 3 | r >> 2) | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2) << 16 | 0xff000000u;
        }
    } else {
        const u32* in = (const u32*)s_soft;
        for (u32 i = 0; i < n; i++)
            out[i] = (in[i] >> 16 & 0xff) | (in[i] & 0xff00) | (in[i] & 0xff) << 16 | 0xff000000u;
    }
    bgfx_update_texture_2d(s_softTex, 0, 0, 0, 0, s_softTexW, s_softTexH, mem, UINT16_MAX);
    SetView(VIEW_SOFT, s_target[s_front], (u32)s_w, (u32)s_h);
    DrawPicture(VIEW_SOFT, (u32)s_w, (u32)s_h, 0, 0, s_w, s_h, s_softTex, 0);
    // The shell unlocks several times per picture, for the cursor alone too: with V-Sync not each time may wait for the
    // screen. What is not shown at once RenderThread shows a moment later.
    s_owed = s_mode.vsync && GetTickCount() - s_shown < 12;
    Frame(!s_owed);
}

typedef struct ReadJob { int back; u32 w, h; u32* P32 rgba; int ok; } ReadJob;

static void ReadJobFn(void* arg)          // a picture as w x h RGBA8, top row first
{
    ReadJob* j = arg;
    if (!s_haveTargets)
        return;
    if (s_smallW != j->w || s_smallH != j->h) {
        if (s_smallW) {
            bgfx_destroy_frame_buffer(s_small);
            bgfx_destroy_texture(s_smallTex);
            bgfx_destroy_texture(s_readTex);
        }
        s_smallW = (u16)j->w;
        s_smallH = (u16)j->h;
        s_smallTex = bgfx_create_texture_2d(s_smallW, s_smallH, false, 1, BGFX_TEXTURE_FORMAT_RGBA8, BGFX_TEXTURE_RT, NULL, 0);
        s_small = bgfx_create_frame_buffer_from_handles(1, &s_smallTex, false);
        s_readTex = bgfx_create_texture_2d(s_smallW, s_smallH, false, 1, BGFX_TEXTURE_FORMAT_RGBA8,
                                           BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK, NULL, 0);
    }
    SetView(VIEW_SHRINK, s_small, j->w, j->h);
    DrawPicture(VIEW_SHRINK, j->w, j->h, 0, 0, (s32)j->w, (s32)j->h, s_color[s_front ^ (j->back != 0)], 1);
    bgfx_texture_region_t dst = {.handle = s_readTex}, src = {.handle = s_smallTex};
    bgfx_touch(VIEW_READ);
    bgfx_blit(VIEW_READ, &dst, &src);
    const u32 ready = bgfx_read_texture(&dst, j->rgba);
    for (int i = 0; i < 8 && Frame(0) < ready; i++) {}
    if (s_bottomUp) {
        for (u32 y = 0; y < j->h / 2; y++) {
            u32 *a = j->rgba + y * j->w, *b = j->rgba + (j->h - 1 - y) * j->w;
            for (u32 x = 0; x < j->w; x++) {
                const u32 t = a[x];
                a[x] = b[x];
                b[x] = t;
            }
        }
    }
    j->ok = 1;
}

// ---- HAL interface ----

int modern_FindApi(const char* name)
{
    for (int i = 0; i < API_COUNT; i++)
        if (lstrcmpiA(s_apis[i].option, name) == 0 || lstrcmpiA(s_apis[i].name, name) == 0)
            return i;
    return -1;
}

int modern_ApiCount(void) { return API_COUNT; }
const char* modern_ApiName(int api) { return api < 0 ? "Direct3D 7" : s_apis[api].name; }
const char* modern_ApiOption(int api) { return api < 0 ? "d3d7" : s_apis[api].option; }

void modern_SetupWindow(void)
{
#ifdef MODERN_HAS_WINDOWED
    windowed_Setup(g_hMainWnd);
#endif
}

u8 modern_Init(s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync, u32 api)
{
    static int first = 1;
    if (!modern_AllocVerts())
        return 0;
    modern_LoadOptions();
    s_mutex = CreateMutexA(NULL, FALSE, NULL);
    s_go = CreateEventA(NULL, FALSE, FALSE, NULL);
    s_done = CreateEventA(NULL, FALSE, FALSE, NULL);
    s_thread = CreateThread(NULL, 0x400000, RenderThread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!s_thread)
        return 0;
    InitJob job = {api < API_COUNT ? api : API_COUNT - 1, first};
    first = 0;
    Call(InitJobFn, &job);
    if (!job.ok) {
        return 0;
    }
    s_up = 1;
    s_mode.width = -1;
    return modern_SetMode(width, height, bpp, borderTop, borderBottom, vsync);
}

u8 modern_SetMode(s16 width, s16 height, u32 bpp, s16 borderTop, s16 borderBottom, u32 vsync)
{
    const s32 modeHeight = (s32)height + borderTop + borderBottom;
    const int sameMode = width == s_mode.width && modeHeight == s_mode.height + s_mode.top + s_mode.bottom &&
                         bpp == s_mode.bpp;
    s_mode.width = width;
    s_mode.height = height;
    s_mode.top = borderTop;
    s_mode.bottom = borderBottom;
    s_mode.bpp = bpp;
    s_mode.vsync = vsync & 1;
#ifndef MODERN_HAS_MENU_SCALE
    g_menuScaleD3D.width = width;         // what menuScale_Width returns then
    g_menuScaleD3D.modeHeight = (s16)modeHeight;
#endif
    menuScale_Pick(width, modeHeight);
    const s32 w = menuScale_Width(), h = menuScale_Height();
    if (sameMode && w == s_w && h == s_h && !modern_OptionsPending())
        return 1;

    if (!sameMode || !s_soft) {
        s_softW = (u32)width;
        s_softH = (u32)modeHeight;
        s_softBpp = (bpp & 0xff) > 16 ? 32 : 16;
        free(s_soft);
        free(s_backCopy);
        s_backCopy = NULL;
        s_soft = calloc(1, s_softW * s_softH * s_softBpp / 8);
        s_stale = 0;
        if (!s_soft)
            return 0;
    }
    const s32 oldW = s_w, oldH = s_h;
    s_w = w;
    s_h = h;
    s_samples = g_modernOptions.samples;
    windowed_Resize((u32)w, (u32)h);
    if (sameMode)                         // perhaps in the middle of a mission, which goes on with its states
        modern_ScaleView(oldW, oldH);
    else
        modern_ResetState();
    Call(ResizeJob, NULL);
    re_Log("modern: %dx%d, drawn in %dx%d, antialiasing %d\n", width, modeHeight, s_w, s_h, s_samples);
    return 1;
}

void modern_Shutdown(void)
{
    if (!s_up)
        return;
    s_up = 0;
    Call(ShutdownJob, NULL);
    WaitAnswering(s_mutex);
    s_job = NULL;
    SetEvent(s_go);
    WaitAnswering(s_thread);
    ReleaseMutex(s_mutex);
    CloseHandle(s_thread);
    modern_FreeVerts();
    free(s_soft);
    free(s_backCopy);
    s_soft = s_backCopy = NULL;
}

static void MaybeShot(void)               // RE_SHOT, see windowed.c
{
    int sec;
    while ((sec = windowed_ShotDue()) >= 0) {
        ReadJob job = {0, (u32)s_w, (u32)s_h, malloc((u32)s_w * (u32)s_h * 4), 0};
        if (!job.rgba)
            return;
        Call(ReadJobFn, &job);
        if (job.ok)
            windowed_SaveShot(sec, job.rgba, job.w, job.h);
        free(job.rgba);
    }
}

void modern_Flip(void)
{
    if (s_mode.vsync && IsIconic(g_hMainWnd))
        windowed_Pace();                  // nothing is shown, so nothing waits
    Call(FlipJob, NULL);
    s_stale = 1;
    MaybeShot();
    if (modern_SizePending())
        modern_ShellResize();
    else if (modern_OptionsPending())     // from the options menu
        modern_SetMode((s16)s_mode.width, (s16)s_mode.height, s_mode.bpp, (s16)s_mode.top, (s16)s_mode.bottom, s_mode.vsync);
}

void modern_Submit(const ModernVert* verts, u32 vertCount, ModernDraw* draws, u32 drawCount, const f32* lightRows,
                   u32 lightRowCount, u8 lightMode, const ModernRt* rt)
{
    SubmitJob job = {verts, vertCount, draws, drawCount, lightRows, lightRowCount, lightMode, rt};
    Call(SubmitJobFn, &job);
}

static int ReadInto(int back, u8* pixels)
{
    const u32 n = s_softW * s_softH;
    ReadJob job = {back, s_softW, s_softH, malloc(n * 4), 0};
    if (!job.rgba)
        return 0;
    Call(ReadJobFn, &job);
    for (u32 i = 0; job.ok && i < n; i++) {
        const u32 p = job.rgba[i], r = p & 0xff, g = p >> 8 & 0xff, b = p >> 16 & 0xff;
        if (s_softBpp == 16)
            ((u16*)pixels)[i] = (u16)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
        else
            ((u32*)pixels)[i] = r << 16 | g << 8 | b;
    }
    free(job.rgba);
    return job.ok;
}

u8 modern_LockFrameBuffer(u8 back, HalFrameBufferInfo* info)
{
    if (!s_soft)
        return 0;
    u8* pixels = s_soft;
    if (back) {
        if (!s_backCopy)
            s_backCopy = calloc(1, s_softW * s_softH * s_softBpp / 8);
        if (!s_backCopy || !ReadInto(1, s_backCopy))
            return 0;
        pixels = s_backCopy;
    } else if (s_stale && ReadInto(0, s_soft)) {
        s_stale = 0;
    }
    s_lockedBack = back != 0;
    memset(info, 0, sizeof *info);
    info->pitch = (s32)(s_softW * s_softBpp / 8);
    info->pixels = pixels + s_mode.top * info->pitch;   // below the top border, as d3d_LockFrameBuffer
    info->width = (u16)s_mode.width;
    info->height = (u16)s_mode.height;
    info->type = 4;
    info->bpp = (u8)s_softBpp;
    if (s_softBpp == 16) {
        info->rShift = 11, info->rBits = 5;
        info->gShift = 5, info->gBits = 6;
        info->bShift = 0, info->bBits = 5;
    } else {
        info->rShift = 16, info->gShift = 8, info->bShift = 0;
        info->rBits = info->gBits = info->bBits = 8;
    }
    return 1;
}

u8 modern_UnlockFrameBuffer(void)
{
    if (s_lockedBack)
        return 1;
    Call(SoftToFront, NULL);
    MaybeShot();
    return 1;
}

int modern_OptionsPending(void)
{
    return s_samples != g_modernOptions.samples;
}

int modern_SizePending(void)
{
#if defined RE_ENHANCEMENTS && defined MODERN_HAS_MENU_SCALE
    return s_up && menuScale_Outdated(s_mode.width, (s32)s_mode.height + s_mode.top + s_mode.bottom);
#else
    return 0;
#endif
}

int modern_Antialiasing(void)
{
    return s_msaa;
}

void modern_ShellResize(void)
{
    if (s_stale && ReadInto(0, s_soft))
        s_stale = 0;
    if (modern_SetMode(s_mode.width, s_mode.height, s_mode.bpp, s_mode.top, s_mode.bottom, s_mode.vsync))
        Call(SoftToFront, NULL);
}

void modern_Repaint(void)                 // window thread; if another call is under way, that one repaints
{
    if (!s_up || WaitForSingleObject(s_mutex, 0) != WAIT_OBJECT_0)
        return;
    if (!s_busy)                          // the window thread can get here from inside its own Call
        Call(FrameJob, NULL);
    ReleaseMutex(s_mutex);
}
#endif
