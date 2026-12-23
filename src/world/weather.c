// The sky object of a level: the dome cut into eight sectors with a skirt along its rim, the planets of the space
// levels, the rain, snow or confetti around the viewer and the level's ambient sounds.
#include "re/hook.h"
#include "hal/hal.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/object.h"
#include "main/hal_helper.h"
#include "main/random.h"
#include "main/fireworks.h"
#include "musyx/lib.h"
#include "weapons/explosions.h"
#include "world/level_params.h"
#include "main/frame_step.h"

#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_DetailLevel     RE_GLOBAL(0x00542FB4, u8)
#define g_InCutscene      RE_GLOBAL(0x005430FC, u8)
#define g_LoopSounds      RE_ARRAY(0x005220B4, LoopSound)
#define g_WeatherCount    RE_GLOBAL(0x005280B0, s32)
#define g_SkyColour_54a19c RE_GLOBAL(0x0054A19C, u32)
#define g_Unk_54A1A0      RE_GLOBAL(0x0054A1A0, u8)
#define g_ConfettiColours RE_ARRAY(0x005280E4, u32)            // [4]

RE_FUNC(0x00455660, void, __fastcall, Sfx_Unk455660, (u8 v));
RE_FUNC(0x00455680, u8, __cdecl, Sfx_Unk455680, (void));
RE_FUNC(0x004CFD70, void, __cdecl, Sky_Unk4CFD70, (void));
RE_FUNC(0x004D02F0, void, __fastcall, Sky_Unk4D02F0, (ModelView* views));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));

u32 __fastcall sndFXVolume(u32 vid, u8 vol);
u32 __fastcall sndFXSurroundPanning(u32 vid, u8 span);
void __fastcall Sky_LinkVisible(const u8* view, void* ring);
void __fastcall Vec_FromAngles(HalVec3* out, u32 unused, f32 unused2, f32 pitch, f32 yaw, f32 roll);
void __fastcall LevelParams_StopSound(const u8* vars);
f32 __cdecl LevelParams_Get30(void);
f32 __cdecl LevelParams_Get34(void);
void __fastcall LevelParams_GetColour(u8* out);
void __fastcall LevelParams_Get38(u32* out);
s32 __cdecl LevelParams_Get40(void);

// Offsets in the sky's own 0xe74 bytes.
enum {
    SKY_DRAWS = 0x00, SKY_SCALE = 0x04, SKY_HEIGHT = 0x08, SKY_FOLLOW = 0x0c, SKY_RIM_Y = 0x10, SKY_RIM_X = 0x14,
    SKY_SPACE = 0x18, SKY_INST = 0x1c,
    SKY_SECTORS = 0x20,         // HalObject[8] of the dome, then [8] of the skirt
    SKY_MESHES = 0x520,         // 16 meshes of 0x10
    SKY_SKIRT_DL = 0x620,       // 30 commands of 0x24
    SKY_SKIRT_VERTS = 0xa58,    // 30 quads of 4 s16[4]
    SKY_PLANET = 0xe18, SKY_PLANETS = 0xe24, SKY_PLANET_DIR = 0xe28, SKY_PLANET_SCALE = 0xe4c,
    SKY_UNK_E58 = 0xe58, SKY_WEATHER = 0xe68, SKY_VOICE = 0xe6c, SKY_TIMER = 0xe70,
    SKY_SIZE = 0xe74
};

// Cuts the dome of the model "sky" into the eight sectors and builds the skirt below the highest rim vertices.
void __fastcall Sky_BuildDome(u8* sky)
{
    s32 maxY = -20000, maxX = -20000;
    u32 fog;
    LevelParams_Get38(&fog);
    LevelParams_GetColour((u8*)&g_SkyColour_54a19c);
    ModelDef* def = Model_FindSimple((const char*)RE_ADDR(0x00528154));
    u8* node = *(u8* P32*)((u8*)def + 0x10);
    const u8* object = *(const u8* P32*)*(u8* P32*)(node + 0xc);
    u8* mesh = *(u8* P32*)(object + 0x20);
    const s16* verts = *(const s16* P32*)(object + 0x24);
    u16 counts[16];             // the dome's faces by sector, then those with a rim vertex
    u16* P32 lists[16];
    __builtin_memset(counts, 0, sizeof counts);
    for (s32 i = 0; i < 16; i++)
        lists[i] = gsys_malloc(RE_AT(mesh + 0xc, u32) << 1, 0);

    u32 numFaces = RE_AT(mesh + 0xc, u32);
    const u8* face = *(const u8* P32*)(mesh + 8);
    for (u32 n = 0; n < numFaces; n++) {
        u32 word = RE_AT(face + 4, const u32);
        if (face[0] & 8) {
            const u16* index = (const u16*)(face + ((word >> 16) & 0xfc));
            for (s32 i = 0; i < 4; i++) {
                const s16* v = verts + index[i] * 4;
                if (v[1] > maxY)
                    maxY = v[1];
                if (v[0] > maxX)
                    maxX = v[0];
            }
        }
        face += (word >> 22) & 0xfc;
    }
    RE_AT(sky + SKY_RIM_Y, f32) = hal_Rounded((long double)maxY * 0.00390625f);
    RE_AT(sky + SKY_RIM_X, f32) = hal_Rounded((long double)maxX * 0.00390625f);

    u32 offset = 0, rim = 0;
    numFaces = RE_AT(mesh + 0xc, u32);
    face = *(const u8* P32*)(mesh + 8);
    for (u32 n = 0; n < numFaces; n++) {
        const u16* index = (const u16*)(face + ((RE_AT(face + 4, const u32) >> 16) & 0xfc));
        const s16* a = verts + index[0] * 4;
        const s16* b = verts + index[1] * 4;
        const s16* c = verts + index[2] * 4;
        // The middle of the edge b-c.
        s16 x = (s16)((b[0] - a[0] * 2 + c[0]) / 2 + a[0]);
        s16 z = (s16)((b[2] - a[2] * 2 + c[2]) / 2 + a[2]);
        s32 sector = (s32)((long double)Math_Atan2(x, z) * 1.2732395f) & 7;
        lists[sector][counts[sector]++] = (u16)offset;
        if ((face[0] & 8) && (s32)rim < 30) {
            for (s32 i = 0; i < 4; i++) {
                s32 d = maxY - verts[index[i] * 4 + 1];
                if (__builtin_abs(d) < 10) {
                    lists[8 + sector][counts[8 + sector]++] = (u16)offset;
                    rim++;
                    break;
                }
            }
        }
        u32 size = (RE_AT(face + 4, const u32) >> 22) & 0xfc;
        face += size;
        offset += size;
    }

    offset &= 0xffff;
    u8* copy = gsys_malloc(offset, 0);
    hal_MemCopy(copy, *(void* P32*)(mesh + 8), offset);
    s32 drop = LevelParams_Get40();
    u8* write = *(u8* P32*)(mesh + 8);
    u32 quads = 0;
    for (s32 s = 0; s < 16; s++) {
        u8* obj = sky + SKY_SECTORS + s * 0x50;
        u32* rec = (u32*)(sky + SKY_MESHES + s * 0x10);
        hal_MemCopy(obj, *(const void* P32*)*(u8* P32*)(*(u8* P32*)((u8*)def + 0x10) + 0xc), 0x50);
        RE_AT(obj, u32) = 0;
        RE_AT(obj + 8, u32) = 0x170008;
        RE_AT(obj + 0xc, u32) = 0;
        RE_AT(obj + 0x20, u32* P32) = rec;
        RE_AT(obj + 0x4c, f32) = 127.0f;
        hal_ClearObjectViewFlags((HalObject*)obj);
        rec[0] = 0;
        rec[1] = 0;
        rec[2] = (u32)write;
        u32 count = counts[s];
        rec[3] = count;
        if ((u32)s < 8) {
            // Put the sector's faces one after the other back into the model's mesh.
            for (u32 i = 0; i < count; i++) {
                const u8* from = copy + lists[s][i];
                hal_MemCopy(write, from, (RE_AT(from + 4, const u32) >> 22) & 0xfc);
                write += (RE_AT(write + 4, u32) >> 22) & 0xfc;
            }
            continue;
        }
        u8* dl = sky + SKY_SKIRT_DL + quads * 0x24;
        u8* vb = sky + SKY_SKIRT_VERTS + quads * 0x80 / 4;
        rec[2] = (u32)dl;
        rec[3] = count;
        RE_AT(obj + 0x24, u8* P32) = vb;
        u32 i = 0;
        if (count > 0) {
            quads += count;
            for (; i < count; i++, dl += 0x24, vb += 0x20) {
                const u8* from = copy + lists[s][i];
                const u16* index = (const u16*)(from + ((RE_AT(from + 4, const u32) >> 16) & 0xfc));
                RE_AT(dl + 4, u32) = 0x090c5000;
                RE_AT(dl + 8, u32) = 0;
                RE_AT(dl, u32) = 0x98;
                RE_AT(dl + 0x14, u32) = g_SkyColour_54a19c;
                RE_AT(dl + 0x18, u32) = g_SkyColour_54a19c;
                RE_AT(dl + 0x1c, u32) = fog;
                RE_AT(dl + 0x20, u32) = fog;
                RE_AT(dl + 0xc, u16) = (u16)(i * 4 + 3);
                RE_AT(dl + 0xe, u16) = (u16)(i * 4 + 2);
                RE_AT(dl + 0x10, u16) = (u16)(i * 4 + 1);
                RE_AT(dl + 0x12, u16) = (u16)(i * 4);
                for (s32 j = 0; j < 4; j++) {
                    s32 d = maxY - verts[index[j] * 4 + 1];
                    if (__builtin_abs(d) >= 10)
                        continue;
                    const u32* a = (const u32*)(verts + index[j] * 4);
                    u32 a0 = a[0], a1 = a[1];
                    RE_AT(vb + 0x18, u32) = a0;
                    RE_AT(vb + 0x1c, u32) = a1;
                    RE_AT(vb, u32) = a0;
                    RE_AT(vb + 4, u32) = a1;
                    // Quirk: the vertex after the last one is read for j = 3.
#ifdef RE_FIXES
                    const u32* b = (const u32*)(verts + index[(j + 1) & 3] * 4);
#else
                    const u32* b = (const u32*)(verts + index[j + 1] * 4);
#endif
                    RE_AT(vb + 0x10, u32) = b[0];
                    RE_AT(vb + 0x14, u32) = b[1];
                    RE_AT(vb + 8, u32) = b[0];
                    RE_AT(vb + 0xc, u32) = b[1];
                    RE_AT(vb + 0x12, u16) += (u16)drop;
                    RE_AT(vb + 0x1a, u16) += (u16)drop;
                    break;
                }
            }
        }
        RE_AT(obj + 0x48, u16) = (u16)(i * 4);
    }
    gsys_free(copy);
    for (s32 i = 0; i < 16; i++)
        gsys_free(lists[i]);
}
RE_HOOK(0x0047EAE0, Sky_BuildDome);

// Builds the particles around the viewer: rain, or confetti on level 21, else snow. Returns the block, whose
// +0x264 is the bitmap record that is drawn.
u8* __fastcall Weather_Create(u8 rain)
{
    if (g_DetailLevel == 2)
        g_WeatherCount = 0x1000;
    else
        g_WeatherCount = g_DetailLevel ? 0xc00 : 0x800;
    u8* w = gsys_malloc(0x304, 0);
    __builtin_memset(w, 0, 0x304);
    u32 bytes = (u32)(g_WeatherCount * 0x118) >> 5;
    u8* groups = gsys_malloc(bytes, 0);
    RE_AT(w, u8* P32) = groups;
    __builtin_memset(groups, 0, (u32)(g_WeatherCount * 0x118) >> 5);
    s32 i = 0;
    for (; i < g_WeatherCount / 32; i++) {
        u8* g = RE_AT(w, u8* P32) + i * 0x118;
        RE_AT(g + 0xc, u8* P32) = w + 4;
        RE_AT(g + 0x10, u8* P32) = w + 0x104;
        RE_AT(g + 8, u8* P32) = g + 0x118;
        RE_AT(g, u32) = 0xffffffff;
    }
    RE_AT(RE_AT(w, u8* P32) + i * 0x118 - 0x110, u32) = 0;
    s16* shape = (s16*)(w + 0x104);
    for (s32 k = 0; k < 32; k++, shape += 4) {
        shape[0] = (s16)((Random_Next() & 0x3f) - 0x20);
        shape[1] = (s16)(rain ? (k * 5 + 100) * 10 : (k * 5 + 50) * 2);
        shape[2] = (s16)((Random_Next() & 0x3f) - 0x20);
    }
    RE_AT(w + 0x270, u8* P32) = w + 0x274;
    RE_AT(w + 0x204, u32) = 0x220f;
    RE_AT(w + 0x274, u8* P32) = w + 0x2a8;
    RE_AT(w + 0x2c8, u8* P32) = w + 0x204;
    RE_AT(w + 0x2b0, u32) = 0x300200;
    if (rain) {
        RE_AT(w + 0x208, u16) = Texture_LoadResource((const char*)RE_ADDR(0x0052817C), NULL, 0);
        RE_AT(w + 0x210, f32) = 6.5f;
        RE_AT(w + 0x20c, f32) = 6.5f;
        RE_AT(w + 0x21c, u32) = RE_ADDR(0x005280F4);
        RE_AT(w + 0x224, f32) = 10.0f;
    } else if (g_StartLevel == 0x15) {
        RE_AT(w + 0x2b0, u32) = 0x360200;
        RE_AT(w + 0x208, u16) = Texture_LoadResource((const char*)RE_ADDR(0x00528174), NULL, 0);
        RE_AT(w + 0x210, f32) = 0.1f;
        RE_AT(w + 0x20c, f32) = 0.1f;
        RE_AT(w + 0x21c, u32) = RE_ADDR(0x005280E4);
        RE_AT(w + 0x224, f32) = 6.0f;
        Fireworks_Init();
    } else {
        RE_AT(w + 0x2b0, u32) = 0x320200;
        RE_AT(w + 0x208, u16) = Texture_LoadResource((const char*)RE_ADDR(0x0052816C), NULL, 0);
        RE_AT(w + 0x210, f32) = 0.01f;
        RE_AT(w + 0x20c, f32) = 0.01f;
        RE_AT(w + 0x21c, u32) = RE_ADDR(0x005280D4);
        RE_AT(w + 0x224, f32) = 2.0f;
    }
    RE_AT(w + 0x220, u16) = 4;
    RE_AT(w + 0x222, u16) = 4;
    RE_AT(w + 0x218, u32) = g_StartLevel == 0x15 ? RE_ADDR(0x005280C4) : RE_ADDR(0x005280B4);
    RE_AT(w + 0x22c, u8* P32) = RE_AT(w, u8* P32);
    __builtin_memset(w + 0x214, 0xff, 4);
    RE_AT(w + 0x228, f32) = hal_Rounded((long double)RE_AT(w + 0x224, f32) * 1.3333334f);
    RE_AT(w + 0x23e, u16) = 0xf800;
    RE_AT(w + 0x240, u16) = 0xe000;
    RE_AT(w + 0x23c, u16) = 0xe000;
    RE_AT(w + 0x246, u16) = 0x2000;
    RE_AT(w + 0x248, u16) = 0x4000;
    RE_AT(w + 0x244, u16) = 0x4000;
    for (s32 k = 0; k < g_WeatherCount; k++) {
        u8* p = RE_AT(w, u8* P32) + (k >> 5) * 0x118 + 0x18 + (k & 31) * 8;
        RE_AT(p, u16) = (u16)((Random_Next() & 0x3fff) - 0x2000);
        RE_AT(p + 2, u16) = (u16)((((s32)Random_Next() >> 1) & 0x1fff) - 0x800);
        RE_AT(p + 4, u16) = (u16)((Random_Next() & 0x3fff) - 0x2000);
        p[7] = (u8)(Random_Next() & 0xc);
        p[6] = (u8)(Random_Next() & 0xc);
    }
    return w;
}
RE_HOOK(0x0047F510, Weather_Create);

static inline u32 Sky_PlayLoop(s32 sound, u8 pan)
{
    return sndFXStart(g_LoopSounds[sound].fxId, g_LoopSounds[sound].maxVol, pan, 0);
}

// Starts the level's weather and continuous sound.
void __fastcall Sky_StartWeather(u8* sky)
{
    switch (g_StartLevel) {
    case 1: case 15:
        RE_AT(sky + SKY_VOICE, u32) = Sky_PlayLoop(4, 0x40);
        break;
    case 5:
        RE_AT(sky + SKY_WEATHER, u8* P32) = Weather_Create(0);
        RE_AT(sky + SKY_VOICE, u32) = Sky_PlayLoop(9, 0x40);
        break;
    case 3:
        RE_AT(sky + SKY_WEATHER, u8* P32) = Weather_Create(1);
        RE_AT(sky + SKY_VOICE, u32) = Sky_PlayLoop(3, 0x40);
        RE_AT(sky + SKY_TIMER, f32) = hal_Rounded((long double)(s16)(Random_Next() & 0xff) * 0.039215688f);
        break;
    case 8:
        RE_AT(sky + SKY_VOICE, u32) = Sky_PlayLoop(118, 0x40);
        RE_AT(sky + SKY_TIMER, f32) = 0.0f;
        break;
    case 2:
        RE_AT(sky + SKY_TIMER, f32) = 0.0f;
        break;
    case 21:
        RE_AT(sky + SKY_WEATHER, u8* P32) = Weather_Create(0);
        RE_AT(sky + SKY_VOICE, u32) = Sky_PlayLoop(2, 0x40);
        break;
    }
}
RE_HOOK(0x0047F380, Sky_StartWeather);

// Counts the timer down; true when it has run out.
static inline bool Sky_Elapsed(u8* sky, f32 dt)
{
    long double t = (long double)RE_AT(sky + SKY_TIMER, f32) - dt;
    RE_AT(sky + SKY_TIMER, f32) = hal_Rounded(t);
    return !(t > 0.0f);
}

// Plays one of three random sounds. A negative pick gives the bits of dt as the voice (never used: it is a quirk).
static inline void Sky_RandomSound(s32 first, s32 second, s32 third, f32 dt)
{
    s32 pick = ((s16)Random_Next() >> 4) % 3;
    u32 voice;
    __builtin_memcpy(&voice, &dt, 4);
    if (pick == 0)
        voice = Sky_PlayLoop(first, (u8)(Random_Next() & 0x7f));
    else if (pick == 1)
        voice = Sky_PlayLoop(second, (u8)(Random_Next() & 0x7f));
    else if (pick == 2)
        voice = Sky_PlayLoop(third, (u8)(Random_Next() & 0x7f));
    if ((s16)(Random_Next() & 0xff) < 0x20)
        sndFXSurroundPanning(voice, 0x7f);
}

static inline void Sky_NextSound(u8* sky, f32 factor, f32 base)
{
    RE_AT(sky + SKY_TIMER, f32) = hal_Rounded((long double)(s16)(Random_Next() & 0xff) * factor + base);
}

// Thunder, birds and the like at random times; the confetti cycles its colours.
void __thiscall Sky_UpdateSounds(u8* sky, f32 dt)
{
    switch (g_StartLevel) {
    case 1: case 15: {
        u8 v = Sfx_Unk455680();
        sndFXVolume(RE_AT(sky + SKY_VOICE, u32), v > 0x40 ? (u8)(0xbf - v) : 0x7f);
        if (g_InCutscene || !Sky_Elapsed(sky, dt))
            break;
        Sky_RandomSound(6, 7, 8, dt);
        Sky_NextSound(sky, 0.01764706f, 2.0f);
        break;
    }
    case 2:
        if (!Sky_Elapsed(sky, dt))
            break;
        Sky_RandomSound(39, 40, 41, dt);
        Sky_NextSound(sky, 0.01764706f, 2.0f);
        break;
    case 3: {
        if (!Sky_Elapsed(sky, dt))
            break;
        u32 voice = Sky_PlayLoop(5, (u8)(Random_Next() & 0x7f));
        if ((s8)(Random_Next() & 0x7f) < 0x20)
            sndFXSurroundPanning(voice, 0x7f);
        Sky_NextSound(sky, 0.05882353f, 2.0f);
        break;
    }
    case 8:
        if (!Sky_Elapsed(sky, dt))
            break;
        Sky_RandomSound(119, 120, 121, dt);
        Sky_NextSound(sky, 0.011764706f, 1.0f);
        break;
    case 21: {
#ifdef RE_ENHANCEMENTS
        if (g_FrameTicks == 0)
            break;
        u32 first = g_ConfettiColours[0];
#else
        u32 first = g_ConfettiColours[0];
#endif
        for (s32 i = 0; i < 3; i++)
            g_ConfettiColours[i] = g_ConfettiColours[i + 1];
        g_ConfettiColours[3] = first;
        break;
    }
    case 18:
        Sfx_Unk455660(0x50);
        break;
    }
}
RE_HOOK(0x0047F9B0, Sky_UpdateSounds);

static void Sky_Make(void* obj)
{
    u8* sky = gsys_malloc(SKY_SIZE, 0);
    RE_AT((u8*)obj + 4, u8* P32) = sky;
    __builtin_memset(sky, 0, SKY_SIZE);
    s32 level = g_StartLevel, model = level;
    switch (level) {
    case 2: case 15:
        model = 1;
        break;
    case 6: case 8: case 16: case 18:
        model = 6;
        RE_AT(sky + SKY_SPACE, u32) = 1;
        break;
    case 14:
        model = 4;
        break;
    case 19:
        model = 5;
        break;
    case 13: case 21:
        model = 12;
        break;
    case 20:
        model = -1;
        break;
    }
    if (model >= 0) {
        char name[0x2c];
        crt_sprintf(name, (const char*)RE_ADDR(0x00528158), model);
        Model_LoadPackage(name, NULL, 2, 0, 0, 0, 0);
        u8* inst = (u8*)Model_CreateInst((const char*)RE_ADDR(0x00528154), NULL);
        RE_AT(sky + SKY_INST, u8* P32) = inst;
        RE_AT(sky + SKY_HEIGHT, f32) = LevelParams_Get30();
        RE_AT(sky + SKY_FOLLOW, f32) = LevelParams_Get34();
        ModelInst* dome = RE_AT(sky + SKY_INST, ModelInst* P32);
        RE_AT(sky + SKY_SCALE, f32) = hal_Rounded((long double)RE_AT((u8*)dome->def + 0x3c, f32) * 10.0);
        if (model == 6)
            RE_AT(sky + SKY_SCALE, f32) = hal_Rounded((long double)RE_AT((u8*)dome->def + 0x3c, f32) * 100.0f);
        if (g_StartLevel == 0x12)
            RE_AT(sky + SKY_SCALE, f32) = hal_Rounded((long double)RE_AT((u8*)dome->def + 0x3c, f32) * 10.0);
        Sky_BuildDome(sky);
    }
    if (RE_AT(sky + SKY_SPACE, u32))
        Sky_Unk4CFD70();
    RE_AT(sky + SKY_DRAWS, u32) = 0;
    RE_AT(sky + SKY_PLANETS, u32) = 0;
    RE_AT(sky + SKY_UNK_E58, u32) = 0;
    if (g_StartLevel == 6 || g_StartLevel == 0x10) {
        Model_LoadPackage((const char*)RE_ADDR(0x00528140), NULL, 0, 0x70000, 0, 0, 0);
        RE_AT(sky + SKY_PLANET, ModelInst* P32) = Model_CreateInst((const char*)RE_ADDR(0x00528134), NULL);
        RE_AT(sky + SKY_PLANET + 4, ModelInst* P32) = Model_CreateInst((const char*)RE_ADDR(0x00528128), NULL);
        HalVec3* dir = (HalVec3*)(sky + SKY_PLANET_DIR);
        if (g_StartLevel == 6) {
            Vec_FromAngles(&dir[0], 0, 2000.0f, 10.0f, 0.0f, 0.0f);
            Vec_FromAngles(&dir[1], 0, 2000.0f, 20.0f, 120.0f, 0.0f);
        } else {
            Vec_FromAngles(&dir[0], 0, 2000.0f, 10.0f, 140.0f, 0.0f);
            Vec_FromAngles(&dir[1], 0, 2000.0f, 20.0f, 260.0f, 0.0f);
        }
        ModelInst* a = RE_AT(sky + SKY_PLANET, ModelInst* P32);
        ModelInst* b = RE_AT(sky + SKY_PLANET + 4, ModelInst* P32);
        RE_AT(sky + SKY_PLANET_SCALE, f32) = hal_Rounded((long double)RE_AT((u8*)a->def + 0x3c, f32) * 12.0f);
        RE_AT(sky + SKY_PLANETS, u32) = 2;
        RE_AT(sky + SKY_PLANET_SCALE + 4, f32) = hal_Rounded((long double)RE_AT((u8*)b->def + 0x3c, f32) * 30.0f);
        g_Unk_54A1A0 = 1;
    }
    Sky_StartWeather(sky);
}

static void Sky_Destroy(u8* sky)
{
    LevelParams_StopSound(sky);
    for (s32 i = 0; i < RE_AT(sky + SKY_PLANETS, s32); i++)
        Model_FreeInst(RE_AT(sky + SKY_PLANET + i * 4, ModelInst* P32));
    if (RE_AT(sky + SKY_INST, ModelInst* P32))
        Model_FreeInst(RE_AT(sky + SKY_INST, ModelInst* P32));
    u8* extra = RE_AT(sky + SKY_UNK_E58, u8* P32);
    if (extra) {
        gsys_free(RE_AT(extra + 0x26b4, void* P32));
        gsys_free(RE_AT(sky + SKY_UNK_E58, void* P32));
    }
    // The particle block is not freed here.
    if (g_StartLevel == 0x15)
        Fireworks_Free();
}

// Puts the sky, planets and particles around the camera into the first view's lists.
static void Sky_Draw(u8* sky, ModelView* views)
{
    u8* lists = (u8*)views;
    f32 dt = RE_AT(lists + 0x290, f32);
    s32 draws = ++RE_AT(sky + SKY_DRAWS, s32);
    u8* w = RE_AT(sky + SKY_WEATHER, u8* P32);
    if (draws == 1 && w)
        *(HalVec3*)(w + 0x2f8) = views->camera->pos;
    if (RE_AT(sky + SKY_SPACE, u32))
        Sky_Unk4D02F0(views);
    const HalVec3* eye = &views->camera->pos;
    f32 x = eye->x, z = eye->z;
    f32 y = hal_Rounded((long double)eye->y / RE_AT(sky + SKY_FOLLOW, f32) + RE_AT(sky + SKY_HEIGHT, f32));
    for (s32 i = 0; i < RE_AT(sky + SKY_PLANETS, s32); i++) {
        if (i == 0 && g_StartLevel == 0x10 && g_Unk_54A1A0 == 0)
            continue;
        u8* node = RE_AT(sky + SKY_PLANET + i * 4, u8* P32) + 0x10;
        u8* data = RE_AT(node + 0xc, u8* P32);
        const HalVec3* dir = (const HalVec3*)(sky + SKY_PLANET_DIR) + i;
        ObjFrame f;
        f.pos.x = hal_Rounded((long double)x + dir->x);
        f.pos.y = hal_Rounded((long double)y + dir->y);
        f.pos.z = hal_Rounded((long double)z + dir->z);
        const HalVec3* c = &views->camera->pos;
        f.fwd.x = hal_Rounded(-((long double)f.pos.x - c->x));
        f.fwd.y = hal_Rounded(-((long double)f.pos.y - c->y));
        f.fwd.z = hal_Rounded(-((long double)f.pos.z - c->z));
        f.up.x = 0.0f;
        f.up.y = 1.0f;
        f.up.z = 0.0f;
        Frame_Orthonormalize(&f);
        Frame_ToMatrix((HalMatrix*)(data + 4), &f, RE_AT(sky + SKY_PLANET_SCALE + i * 4, f32));
        u8* P32* list = (u8* P32*)(lists + (RE_AT(sky + SKY_SPACE, u32) ? 0xc : 8));
        RE_AT(node, u8* P32) = *list;
        *list = node;
    }
    w = RE_AT(sky + SKY_WEATHER, u8* P32);
    if (w) {
        const HalVec3* c = &views->camera->pos;
        long double dx = (long double)RE_AT(w + 0x2f8, f32) - c->x;
        f32 dy = hal_Rounded((long double)RE_AT(w + 0x2fc, f32) - c->y);
        f32 dz = hal_Rounded((long double)RE_AT(w + 0x300, f32) - c->z);
        *(HalVec3*)(w + 0x2f8) = *c;
        dy = hal_Rounded((long double)dy * 64.0f);
        dz = hal_Rounded((long double)dz * 64.0f);
        RE_AT(w + 0x234, u16) = (u16)(s32)(dx * 64.0f / dt);
        RE_AT(w + 0x236, u16) = (u16)(s32)((long double)dy / dt);
        RE_AT(w + 0x238, u16) = (u16)(s32)((long double)dz / dt);
        HalMatrix* m = (HalMatrix*)(w + 0x278);
        hal_MtxSetScale(m, 4.0f, 4.0f, 4.0f);
        c = &views->camera->pos;
        hal_MtxAddTranslation(m, c->x, c->y, c->z);
        RE_AT(w + 0x230, f32) = dt;
        u8* P32* link = (u8* P32*)(lists + 0x14);
        while (*link)
            link = (u8* P32*)*link;
        *link = w + 0x264;
        RE_AT(w + 0x264, u8* P32) = NULL;
    }
    u8* inst = RE_AT(sky + SKY_INST, u8* P32);
    if (inst) {
        u8* node = inst + 0x10;
        HalMatrix* m = (HalMatrix*)(RE_AT(node + 0xc, u8* P32) + 4);
        f32 scale = RE_AT(sky + SKY_SCALE, f32);
        hal_MtxSetScale(m, scale, scale, scale);
        hal_MtxAddTranslation(m, x, y, z);
        Sky_LinkVisible((const u8*)views->camera, sky);
        RE_AT(node, u8* P32) = RE_AT(lists + 8, u8* P32);
        RE_AT(lists + 8, u8* P32) = node;
    }
    Sky_UpdateSounds(sky, dt);
}

// Handler of the sky object.
u32 __fastcall Sky_Handler(void* obj, u32 msg, ModelView* views)
{
    u8* sky = RE_AT((u8*)obj + 4, u8* P32);
    switch ((u16)msg) {
    case 1:
        Sky_Make(obj);
        break;
    case 2:
        Sky_Destroy(sky);
        break;
    case 4:
        Sky_Draw(sky, views);
        break;
    }
    return 1;
}
RE_HOOK(0x0047E3B0, Sky_Handler);
