// The sky object of a level: the dome cut into eight sectors with a skirt along its rim, the planets of the space
// levels, the rain, snow or confetti around the viewer and the level's ambient sounds.
#include "re/hook.h"
#include "hal/hal.h"
#include "gsys/gsys.h"
#include "main/frame.h"
#include "main/gameloop.h"
#include "main/model.h"
#include "main/object.h"
#include "main/hal_helper.h"
#include "main/random.h"
#include "main/fireworks.h"
#include "musyx/lib.h"
#include "weapons/explosions.h"
#include "world/level_params.h"
#include "world/weather.h"
#include "main/frame_step.h"

#define g_StartLevel      RE_GLOBAL(0x00542D34, u8)
#define g_DetailLevel     RE_GLOBAL(0x00542FB4, u8)
#define g_InCutscene      RE_GLOBAL(0x005430FC, u8)
#define g_LoopSounds      RE_ARRAY(0x005220B4, LoopSound)
#define g_WeatherCount    RE_GLOBAL(0x005280B0, s32)
#define g_SkirtColour     RE_GLOBAL(0x0054A19C, u32)
#define g_Unk_54A1A0      RE_GLOBAL(0x0054A1A0, u8)
#define g_ConfettiColours RE_ARRAY(0x005280E4, u32)            // [4]

RE_FUNC(0x00455660, void, __fastcall, Sound_SetReverb, (u8 v));
RE_FUNC(0x00455680, u8, __cdecl, Sound_GetReverb, (void));
RE_FUNC(0x004CFD70, void, __cdecl, Debris_Init, (void));
RE_FUNC(0x004D02F0, void, __fastcall, Debris_Update, (ModelView* views));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));

u32 __fastcall sndFXVolume(u32 vid, u8 vol);
u32 __fastcall sndFXSurroundPanning(u32 vid, u8 span);
void __fastcall Vec_FromAngles(HalVec3* out, u32 unused, f32 unused2, f32 pitch, f32 yaw, f32 roll);
f32 __cdecl LevelParams_GetSkyHeight(void);
f32 __cdecl LevelParams_GetSkyFollow(void);
void __fastcall LevelParams_GetColour(u8* out);
void __fastcall LevelParams_GetRimColour(u32* out);
s32 __cdecl LevelParams_GetSkirtDrop(void);

// Cuts the dome of the model "sky" into the eight sectors and builds the skirt below the highest rim vertices.
void __fastcall Sky_BuildDome(Sky* sky)
{
    s32 maxY = -20000, maxX = -20000;
    u32 fog;
    LevelParams_GetRimColour(&fog);
    LevelParams_GetColour((u8*)&g_SkirtColour);
    ModelDef* def = Model_FindSimple((const char*)RE_ADDR(0x00528154));
    const HalObject* object = def->root->node.data->objects;
    const HalMesh* mesh = object->prims;
    const s16* verts = object->verts;
    u16 counts[16];             // the dome's faces by sector, then those with a rim vertex
    u16* lists[16];
    __builtin_memset(counts, 0, sizeof counts);
    for (s32 i = 0; i < 16; i++)
        lists[i] = gsys_malloc(mesh->numPolys << 1, 0);

    u32 numFaces = mesh->numPolys;
    const u8* face = (const u8*)mesh->polys;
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
    sky->rimY = hal_Rounded((long double)maxY * 0.00390625f);
    sky->rimX = hal_Rounded((long double)maxX * 0.00390625f);

    u32 offset = 0, rim = 0;
    numFaces = mesh->numPolys;
    face = (const u8*)mesh->polys;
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
    hal_MemCopy(copy, mesh->polys, offset);
    s32 drop = LevelParams_GetSkirtDrop();
    u8* write = (u8*)mesh->polys;
    u32 quads = 0;
    for (s32 s = 0; s < 16; s++) {
        HalObject* obj = &sky->sectors[s];
        HalMesh* rec = &sky->meshes[s];
        hal_MemCopy(obj, def->root->node.data->objects, sizeof(HalObject));
        obj->next = NULL;
        obj->flags = 0x170008;
        obj->renderFlags = 0;
        obj->prims = rec;
        obj->fogDist = 127.0f;
        hal_ClearObjectViewFlags(obj);
        rec->next = NULL;
        rec->unk_04 = 0;
        rec->polys = (u32*)write;
        u32 count = counts[s];
        rec->numPolys = count;
        if ((u32)s < 8) {
            // Put the sector's faces one after the other back into the model's mesh.
            for (u32 i = 0; i < count; i++) {
                const u8* from = copy + lists[s][i];
                hal_MemCopy(write, from, (RE_AT(from + 4, const u32) >> 22) & 0xfc);
                write += (RE_AT(write + 4, u32) >> 22) & 0xfc;
            }
            continue;
        }
        SkirtPoly* poly = &sky->skirtPolys[quads];
        s16 (*quad)[4] = sky->skirtVerts[quads];
        rec->polys = (u32*)poly;
        rec->numPolys = count;
        obj->verts = quad;
        u32 i = 0;
        if (count > 0) {
            quads += count;
            for (; i < count; i++, poly++, quad += 4) {
                const u8* from = copy + lists[s][i];
                const u16* index = (const u16*)(from + ((RE_AT(from + 4, const u32) >> 16) & 0xfc));
                poly->offsets = 0x090c5000;
                poly->material = 0;
                poly->flags = 0x98;
                poly->colour[0] = g_SkirtColour;
                poly->colour[1] = g_SkirtColour;
                poly->colour[2] = fog;
                poly->colour[3] = fog;
                poly->index[0] = (u16)(i * 4 + 3);
                poly->index[1] = (u16)(i * 4 + 2);
                poly->index[2] = (u16)(i * 4 + 1);
                poly->index[3] = (u16)(i * 4);
                for (s32 j = 0; j < 4; j++) {
                    s32 d = maxY - verts[index[j] * 4 + 1];
                    if (__builtin_abs(d) >= 10)
                        continue;
                    const u32* a = (const u32*)(verts + index[j] * 4);
                    u32 a0 = a[0], a1 = a[1];
                    ((u32*)quad[3])[0] = a0;
                    ((u32*)quad[3])[1] = a1;
                    ((u32*)quad[0])[0] = a0;
                    ((u32*)quad[0])[1] = a1;
                    // Quirk: the vertex after the last one is read for j = 3.
#ifdef RE_FIXES
                    const u32* b = (const u32*)(verts + index[(j + 1) & 3] * 4);
#else
                    const u32* b = (const u32*)(verts + index[j + 1] * 4);
#endif
                    ((u32*)quad[2])[0] = b[0];
                    ((u32*)quad[2])[1] = b[1];
                    ((u32*)quad[1])[0] = b[0];
                    ((u32*)quad[1])[1] = b[1];
                    quad[2][1] += (s16)drop;
                    quad[3][1] += (s16)drop;
                    break;
                }
            }
        }
        obj->numVerts = (u16)(i * 4);
    }
    gsys_free(copy);
    for (s32 i = 0; i < 16; i++)
        gsys_free(lists[i]);
}
RE_HOOK(0x0047EAE0, Sky_BuildDome);

// Builds the particles around the viewer: rain, or confetti on level 21, else snow.
Weather* __fastcall Weather_Create(u8 rain)
{
    if (g_DetailLevel == 2)
        g_WeatherCount = 0x1000;
    else
        g_WeatherCount = g_DetailLevel ? 0xc00 : 0x800;
    Weather* w = gsys_malloc(sizeof(Weather), 0);
    __builtin_memset(w, 0, sizeof(Weather));
    u32 bytes = (u32)(g_WeatherCount * sizeof(HalHeightCell)) >> 5;
    HalHeightCell* cells = gsys_malloc(bytes, 0);
    w->cells = cells;
    __builtin_memset(cells, 0, (u32)(g_WeatherCount * sizeof(HalHeightCell)) >> 5);
    s32 i = 0;
    for (; i < g_WeatherCount / 32; i++) {
        HalHeightCell* c = &w->cells[i];
        c->state = w->state;
        c->velocityA = w->fall;
        c->next = c + 1;
        c->enabled = 0xffffffff;
    }
    w->cells[i - 1].next = NULL;
    s16 (*fall)[4] = w->fall;
    for (s32 k = 0; k < 32; k++, fall++) {
        (*fall)[0] = (s16)((Random_Next() & 0x3f) - 0x20);
        (*fall)[1] = (s16)(rain ? (k * 5 + 100) * 10 : (k * 5 + 50) * 2);
        (*fall)[2] = (s16)((Random_Next() & 0x3f) - 0x20);
    }
    w->node.data = &w->data;
    w->map.flags = 0x220f;
    w->data.objects = &w->object;
    w->object.prims = &w->map;
    w->object.flags = 0x300200;
    if (rain) {
        w->map.material = Texture_LoadResource((const char*)RE_ADDR(0x0052817C), NULL, 0);
        w->map.height = 6.5f;
        w->map.width = 6.5f;
        w->map.sizes = (const u16 (*)[2])RE_ADDR(0x005280F4);
        w->map.maxWidth = 10.0f;
    } else if (g_StartLevel == 0x15) {
        w->object.flags = 0x360200;
        w->map.material = Texture_LoadResource((const char*)RE_ADDR(0x00528174), NULL, 0);
        w->map.height = 0.1f;
        w->map.width = 0.1f;
        w->map.sizes = (const u16 (*)[2])RE_ADDR(0x005280E4);
        w->map.maxWidth = 6.0f;
        Fireworks_Init();
    } else {
        w->object.flags = 0x320200;
        w->map.material = Texture_LoadResource((const char*)RE_ADDR(0x0052816C), NULL, 0);
        w->map.height = 0.01f;
        w->map.width = 0.01f;
        w->map.sizes = (const u16 (*)[2])RE_ADDR(0x005280D4);
        w->map.maxWidth = 2.0f;
    }
    w->map.numColours = 4;
    w->map.numSizes = 4;
    w->map.colours = (const u8 (*)[4])(g_StartLevel == 0x15 ? RE_ADDR(0x005280C4) : RE_ADDR(0x005280B4));
    w->map.cells = w->cells;
    __builtin_memset(w->map.rgba, 0xff, 4);
    w->map.maxHeight = hal_Rounded((long double)w->map.maxWidth * 1.3333334f);
    w->map.wrapBox[1] = (s16)0xf800;
    w->map.wrapBox[2] = (s16)0xe000;
    w->map.wrapBox[0] = (s16)0xe000;
    w->map.wrapBox[5] = 0x2000;
    w->map.wrapBox[6] = 0x4000;
    w->map.wrapBox[4] = 0x4000;
    for (s32 k = 0; k < g_WeatherCount; k++) {
        HalPoint* p = &w->cells[k >> 5].points[k & 31];
        p->pos[0] = (s16)((Random_Next() & 0x3fff) - 0x2000);
        p->pos[1] = (s16)((((s32)Random_Next() >> 1) & 0x1fff) - 0x800);
        p->pos[2] = (s16)((Random_Next() & 0x3fff) - 0x2000);
        p->colour = (u8)(Random_Next() & 0xc);
        p->size = (u8)(Random_Next() & 0xc);
    }
    return w;
}
RE_HOOK(0x0047F510, Weather_Create);

static inline u32 Sky_PlayLoop(s32 sound, u8 pan)
{
    return sndFXStart(g_LoopSounds[sound].fxId, g_LoopSounds[sound].maxVol, pan, 0);
}

// Starts the level's weather and continuous sound.
void __fastcall Sky_StartWeather(Sky* sky)
{
    switch (g_StartLevel) {
    case 1: case 15:
        sky->voice = Sky_PlayLoop(4, 0x40);
        break;
    case 5:
        sky->weather = Weather_Create(0);
        sky->voice = Sky_PlayLoop(9, 0x40);
        break;
    case 3:
        sky->weather = Weather_Create(1);
        sky->voice = Sky_PlayLoop(3, 0x40);
        sky->timer = hal_Rounded((long double)(s16)(Random_Next() & 0xff) * 0.039215688f);
        break;
    case 8:
        sky->voice = Sky_PlayLoop(118, 0x40);
        sky->timer = 0.0f;
        break;
    case 2:
        sky->timer = 0.0f;
        break;
    case 21:
        sky->weather = Weather_Create(0);
        sky->voice = Sky_PlayLoop(2, 0x40);
        break;
    }
}
RE_HOOK(0x0047F380, Sky_StartWeather);

// Counts the timer down; true when it has run out.
static inline bool Sky_Elapsed(Sky* sky, f32 dt)
{
    long double t = (long double)sky->timer - dt;
    sky->timer = hal_Rounded(t);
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

static inline void Sky_NextSound(Sky* sky, f32 factor, f32 base)
{
    sky->timer = hal_Rounded((long double)(s16)(Random_Next() & 0xff) * factor + base);
}

// Thunder, birds and the like at random times; the confetti cycles its colours.
void __thiscall Sky_UpdateSounds(Sky* sky, f32 dt)
{
    switch (g_StartLevel) {
    case 1: case 15: {
        u8 v = Sound_GetReverb();
        sndFXVolume(sky->voice, v > 0x40 ? (u8)(0xbf - v) : 0x7f);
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
        Sound_SetReverb(0x50);
        break;
    }
}
RE_HOOK(0x0047F9B0, Sky_UpdateSounds);

static void Sky_Make(GameObj* obj)
{
    Sky* sky = gsys_malloc(sizeof(Sky), 0);
    obj->mem = sky;
    __builtin_memset(sky, 0, sizeof(Sky));
    s32 level = g_StartLevel, model = level;
    switch (level) {
    case 2: case 15:
        model = 1;
        break;
    case 6: case 8: case 16: case 18:
        model = 6;
        sky->space = 1;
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
        sky->inst = Model_CreateInst((const char*)RE_ADDR(0x00528154), NULL);
        sky->height = LevelParams_GetSkyHeight();
        sky->follow = LevelParams_GetSkyFollow();
        ModelInst* dome = sky->inst;
        sky->scale = hal_Rounded((long double)*(const f32*)&dome->def->scale * 10.0);
        if (model == 6)
            sky->scale = hal_Rounded((long double)*(const f32*)&dome->def->scale * 100.0f);
        if (g_StartLevel == 0x12)
            sky->scale = hal_Rounded((long double)*(const f32*)&dome->def->scale * 10.0);
        Sky_BuildDome(sky);
    }
    if (sky->space)
        Debris_Init();
    sky->draws = 0;
    sky->numPlanets = 0;
    sky->unk_e58 = 0;
    if (g_StartLevel == 6 || g_StartLevel == 0x10) {
        Model_LoadPackage((const char*)RE_ADDR(0x00528140), NULL, 0, 0x70000, 0, 0, 0);
        sky->planets[0] = Model_CreateInst((const char*)RE_ADDR(0x00528134), NULL);
        sky->planets[1] = Model_CreateInst((const char*)RE_ADDR(0x00528128), NULL);
        HalVec3* dir = sky->planetDir;
        if (g_StartLevel == 6) {
            Vec_FromAngles(&dir[0], 0, 2000.0f, 10.0f, 0.0f, 0.0f);
            Vec_FromAngles(&dir[1], 0, 2000.0f, 20.0f, 120.0f, 0.0f);
        } else {
            Vec_FromAngles(&dir[0], 0, 2000.0f, 10.0f, 140.0f, 0.0f);
            Vec_FromAngles(&dir[1], 0, 2000.0f, 20.0f, 260.0f, 0.0f);
        }
        ModelInst* a = sky->planets[0];
        ModelInst* b = sky->planets[1];
        sky->planetScale[0] = hal_Rounded((long double)*(const f32*)&a->def->scale * 12.0f);
        sky->numPlanets = 2;
        sky->planetScale[1] = hal_Rounded((long double)*(const f32*)&b->def->scale * 30.0f);
        g_Unk_54A1A0 = 1;
    }
    Sky_StartWeather(sky);
}

static void Sky_Destroy(Sky* sky)
{
    LevelParams_StopSound(sky);
    for (s32 i = 0; i < sky->numPlanets; i++)
        Model_FreeInst(sky->planets[i]);
    if (sky->inst)
        Model_FreeInst(sky->inst);
    SkyExtra* extra = sky->unk_e58;
    if (extra) {
        gsys_free(extra->unk_26b4);
        gsys_free(sky->unk_e58);
    }
    // The particle block is not freed here.
    if (g_StartLevel == 0x15)
        Fireworks_Free();
}

// Puts the sky, planets and particles around the camera into the first view's lists.
static void Sky_Draw(Sky* sky, ModelView* views)
{
    f32 dt = ((const DrawMsg*)views)->dt;
    s32 draws = ++sky->draws;
    Weather* w = sky->weather;
    if (draws == 1 && w)
        w->eye = views->camera->pos;
    if (sky->space)
        Debris_Update(views);
    const HalVec3* eye = &views->camera->pos;
    f32 x = eye->x, z = eye->z;
    f32 y = hal_Rounded((long double)eye->y / sky->follow + sky->height);
    for (s32 i = 0; i < sky->numPlanets; i++) {
        if (i == 0 && g_StartLevel == 0x10 && g_Unk_54A1A0 == 0)
            continue;
        HalNode* node = &sky->planets[i]->nodes[0].node;
        HalNodeData* data = node->data;
        const HalVec3* dir = &sky->planetDir[i];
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
        Frame_ToMatrix(&data->local, &f, sky->planetScale[i]);
        HalNode** list = &views->lists[sky->space ? 1 : 0];
        node->next = *list;
        *list = node;
    }
    w = sky->weather;
    if (w) {
        const HalVec3* c = &views->camera->pos;
        long double dx = (long double)w->eye.x - c->x;
        f32 dy = hal_Rounded((long double)w->eye.y - c->y);
        f32 dz = hal_Rounded((long double)w->eye.z - c->z);
        w->eye = *c;
        dy = hal_Rounded((long double)dy * 64.0f);
        dz = hal_Rounded((long double)dz * 64.0f);
        w->map.velocity[0] = (u16)(s32)(dx * 64.0f / dt);
        w->map.velocity[1] = (u16)(s32)((long double)dy / dt);
        w->map.velocity[2] = (u16)(s32)((long double)dz / dt);
        HalMatrix* m = &w->data.local;
        hal_MtxSetScale(m, 4.0f, 4.0f, 4.0f);
        c = &views->camera->pos;
        hal_MtxAddTranslation(m, c->x, c->y, c->z);
        w->map.frameTime = dt;
        HalNode** link = &views->lists[3];
        while (*link)
            link = &(*link)->next;
        *link = &w->node;
        w->node.next = NULL;
    }
    ModelInst* inst = sky->inst;
    if (inst) {
        HalNode* node = &inst->nodes[0].node;
        HalMatrix* m = &node->data->local;
        f32 scale = sky->scale;
        hal_MtxSetScale(m, scale, scale, scale);
        hal_MtxAddTranslation(m, x, y, z);
        Sky_LinkVisible((const ObjFrame*)views->camera, sky);
        node->next = views->lists[0];
        views->lists[0] = node;
    }
    Sky_UpdateSounds(sky, dt);
}

// Handler of the sky object.
u32 __fastcall Sky_Handler(GameObj* obj, u32 msg, ModelView* views)
{
    Sky* sky = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE:
        Sky_Make(obj);
        break;
    case MSG_DESTROY:
        Sky_Destroy(sky);
        break;
    case MSG_DRAW:
        Sky_Draw(sky, views);
        break;
    }
    return 1;
}
RE_HOOK(0x0047E3B0, Sky_Handler);
