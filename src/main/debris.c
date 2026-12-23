// Bits of debris blown past the player, and a sheet of 8 by 8 textured squares drawn under the camera. Four puffs of up
// to fifty bits share one pool.
#include <string.h>
#include "re/hook.h"
#include "craft/craft_vars.h"
#include "gsys/gsys.h"
#include "main/debris.h"
#include "main/gameloop.h"
#include "main/hal_helper.h"
#include "main/random.h"
#include "main/frame_step.h"

enum { BITS = 50, EMITTERS = 4, NONE = 0xFF };

#define g_Debris            RE_GLOBAL(0x005580EC, struct Debris* P32)
#define g_BitTexture        RE_GLOBAL(0x005580F0, u16)
#define g_BitsFreed         RE_GLOBAL(0x005580F4, u32)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
#define g_LoopMode          RE_GLOBAL(0x00543858, u32)
#define g_PlayerCraft       RE_ARRAY(0x0054C700, CraftVars* P32)
#define g_GameConfig g_PlayerCraft[0]          // the player's craft variables
#define g_TileKinds         RE_ARRAY(0x00532258, u8)            // [64] 0: no texture, 1: flag 2

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* fmt, ...));

typedef struct DebrisBit {
    struct DebrisBit* P32 next;         // of the draw chain
    s16 pos[3];                     // +04 from its puff, in sixteenths
    u8 unk_0a[2];
    u16 size;                       // +0c
    u16 material;
    s16 life;                       // +10 milliseconds before it fades
    u16 fade;                       // +12
    s16 alpha;                      // +14
    u8 unk_16[6];
    f32 width, height;              // +1c
    u8 unk_24[4];
    u8 colour[4];                   // +28
} DebrisBit;                        // 0x2c
_Static_assert(sizeof(DebrisBit) == 0x2c, "DebrisBit");

typedef struct DebrisPuff {
    HalNode node;                   // the draw list entry
    HalNodeData data;               // +10
    HalObject obj;                  // +44 its prims: the bits
    HalVec3 pos;                    // +94
    u8 head;                        // +a0 first bit, 0xff: none
    u8 unk_a1[3];
} DebrisPuff;                       // 0xa4
_Static_assert(sizeof(DebrisPuff) == 0xa4, "DebrisPuff");

typedef struct Debris {
    DebrisBit bits[BITS];
    u8 freeList[BITS];              // +898
    u8 nextOf[BITS];                // +8ca
    u8 freeCount;                   // +8fc
    u8 unk_8fd[3];
    DebrisPuff puffs[EMITTERS];     // +900
    u16 bitMaterial;                // +b90
    u8 delay;                       // +b92 bits left before another puff may start
    u8 current;                     // +b93
    HalNode sheetNode;              // +b94
    HalNodeData sheetData;          // +ba4
    HalObject sheetObj;             // +bd8
    HalMesh sheetMesh;              // +c28
    HalQuad quads[64];              // +c38
    s16 verts[81][4];               // +1638
    f32 sheetScale;                 // +18c0
    f32 sheetHeight;                // +18c4
} Debris;                           // 0x18c8
_Static_assert(sizeof(Debris) == 0x18c8, "Debris");

// A tile of the resource; the next starts at a multiple of four after it.
typedef struct DebrisTile {
    u32 size;                       // without itself
    HalTexInfo tex;                 // +04 followed by the pixels, its pointers are offsets in the file
} DebrisTile;

void __cdecl Debris_LoadSheet(void)
{
    u32 size = gsys_GetResourceLength(g_LevelResGroup, (const char*)RE_ADDR(0x005322B4));     // "theeds/naboo_p"
    u8* data = gsys_malloc(size, 4);
    if (data == NULL)
        data = gsys_malloc(size, 0);
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, (const char*)RE_ADDR(0x005322B4), 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, size, data);
    gsys_UnloadResource(g_GameThreadId, slot);

    u16 materials[64];
    u32 offset = 0;
    for (int i = 0; i < 64; i++) {
        DebrisTile* tile = (DebrisTile*)(data + offset);
        if (g_TileKinds[i] == 0) {
            materials[i] = 0;
        } else {
            HalTexInfo* tex = &tile->tex;
            Bitmap_Relocate(tex, (u32)(uintptr_t)tex);
            tex->flags |= 0x80000000;
            HalMaterial material;
            crt_sprintf(material.name, (const char*)RE_ADDR(0x005322AC), i);     // "npl%d"
            tex->name = material.name;
            material.flags = 1;
            materials[i] = hal_MaterialCreateAuto(&material, tex, 0);
        }
        offset += (tile->size + 7) & ~3u;
    }
    gsys_free(data);

    Debris* d = g_Debris;
    for (int z = 0; z < 9; z++) {
        for (int x = 0; x < 9; x++) {
            s16* v = d->verts[z * 9 + x];
            v[0] = (s16)((x - 4) * 256);
            v[1] = 0;
            v[2] = (s16)((z - 4) * 256);
        }
    }
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            int i = row * 8 + col;
            HalQuad* q = &d->quads[i];
            q->flags = HALPOLY_TEXTURED | HALPOLY_QUAD;
            q->layout = 0x0A0C9005;
            q->material = 0;
            if (g_TileKinds[i] == 0)
                q->flags |= HALPOLY_SKIP;
            if (g_TileKinds[i] == 1)
                q->flags |= HALPOLY_TRANS;
            q->uv[0][0] = 0;
            q->material = (u32)materials[i] << 16;
            q->uv[0][1] = 0;
            q->index[0] = (u16)(col + row * 9);
            q->index[1] = (u16)(col + row * 9 + 1);
            q->index[2] = (u16)(col + row * 9 + 10);
            q->index[3] = (u16)(col + row * 9 + 9);
            q->uv[1][0] = 0x1000;
            q->uv[1][1] = 0;
            q->uv[2][0] = 0x1000;
            q->uv[2][1] = 0x1000;
            q->uv[3][0] = 0;
            q->uv[3][1] = 0x1000;
            memset(q->rgba, 0xFF, 4);
        }
    }
    d->sheetNode.data = &d->sheetData;
    d->sheetData.objects = &d->sheetObj;
    d->sheetObj.flags = 0x170008;
    d->sheetObj.verts = d->verts;
    d->sheetObj.numVerts = 81;
    d->sheetObj.prims = &d->sheetMesh;
    d->sheetMesh.polys = (u32*)d->quads;
    d->sheetMesh.numPolys = 64;
    d->sheetScale = 50.0f;
    d->sheetHeight = 70.0f;
    if (g_StartLevel == 0x10)
        d->sheetHeight = 130.0f;
}
RE_HOOK(0x004CFF40, Debris_LoadSheet);

void __cdecl Debris_Init(void)
{
    g_BitTexture = Texture_LoadResource((const char*)RE_ADDR(0x005322A4), NULL, 0);      // "debris"
    if (g_StartLevel == 8 || g_StartLevel == 0x12) {
        g_Debris = NULL;
        return;
    }
    Debris* d = gsys_malloc(sizeof(Debris), 0);
    g_Debris = d;
    memset(d, 0, sizeof(Debris));
    d->bitMaterial = Texture_LoadResource((const char*)RE_ADDR(0x005322A4), NULL, 0);
    for (int i = 0; i < BITS; i++) {
        d->bits[i].size = 0x300;
        d->bits[i].material = d->bitMaterial;
        memset(d->bits[i].colour, 0xFF, 4);
        d->freeList[i] = (u8)i;
    }
    d->freeCount = BITS;
    for (int i = 0; i < EMITTERS; i++) {
        DebrisPuff* puff = &d->puffs[i];
        puff->node.data = &puff->data;
        puff->data.objects = &puff->obj;
        puff->obj.flags = 0x40160000;
        puff->obj.prims = NULL;
        puff->head = NONE;
    }
    d->delay = 0;
    d->current = 0;
    Debris_LoadSheet();
}
RE_HOOK(0x004CFD70, Debris_Init);

static long double Spread(void)
{
    return (long double)(s16)Random_Next() * RE_GLOBAL(0x0051A7CC, f32) - 0.25f;
}

static void NewBit(Debris* d, DebrisPuff* puff, const ObjFrame* frame)
{
    d->freeCount--;
    u8 index = d->freeList[d->freeCount];
    d->nextOf[index] = puff->head;
    puff->head = index;
    DebrisBit* bit = &d->bits[index];

    // A direction near the craft's nose.
    HalVec3 v = frame->fwd, side;
    hal_VecCross(&side, &frame->fwd, &frame->up);
    long double a = Spread();
    v.x = (f32)(a * frame->up.x + v.x);
    v.y = (f32)(a * frame->up.y + v.y);
    v.z = (f32)(a * frame->up.z + v.z);
    long double b = Spread();
    v.x = (f32)(side.x * b + v.x);
    v.y = (f32)(side.y * b + v.y);
    v.z = (f32)(side.z * b + v.z);
    hal_VecNormalize(&v);
    bit->pos[0] = (s16)(s32)(((long double)v.x * 175.0f + frame->pos.x - puff->pos.x) * 16.0f);
    bit->pos[1] = (s16)(s32)(((long double)v.y * 175.0f + frame->pos.y - puff->pos.y) * 16.0f);
    bit->pos[2] = (s16)(s32)(((long double)v.z * 175.0f + frame->pos.z - puff->pos.z) * 16.0f);
    bit->life = 1000;
    bit->fade = 0x10;
    bit->alpha = 0;
    f32 size = (f32)((long double)(s16)Random_Next() * RE_GLOBAL(0x0051B95C, f32) + 0.003f);
    bit->height = size;
    bit->width = size;
    u8 grey = (u8)((Random_Next() & 0x7F) + 0x80);
    bit->colour[3] = 0;
    bit->colour[0] = bit->colour[1] = bit->colour[2] = grey;
}

void __fastcall Debris_Update(ModelView* views)
{
    const ObjFrame* frame = &g_GameConfig->obj->body.frame;
    Debris* d = g_Debris;
    if (d == NULL)
        return;
    DebrisPuff* puff = &d->puffs[d->current];
    if (d->delay == 0) {
        u32 next = (d->current + 1) % EMITTERS;
        if (d->puffs[next].head == NONE) {
            d->current = (u8)next;
            d->delay = 10;
            puff = &d->puffs[next];
            puff->pos = frame->pos;
            hal_MtxSetScale(&puff->data.local, 16.0f, 16.0f, 16.0f);
            hal_MtxAddTranslation(&puff->data.local, puff->pos.x, puff->pos.y, puff->pos.z);
        }
    }
#ifdef RE_ENHANCEMENTS
    for (s32 n = 0; n < g_FrameTicks && d->freeCount > 0; n++) {
        NewBit(d, puff, frame);
#else
    if (d->freeCount > 0) {
        NewBit(d, puff, frame);
#endif
        if (d->delay > 0)
            d->delay--;
    }

    // The frame time is in the unused word of the third view.
#ifdef RE_ENHANCEMENTS
    u16 step = (u16)Frame_Count(33, g_FrameSteps);
#else
    u16 step = (u16)(s32)((long double)((const DrawMsg*)views)->dt * 1000.0f);
#endif
    for (int i = 0; i < EMITTERS; i++) {
        puff = &d->puffs[i];
        DebrisBit* P32* chain = (DebrisBit* P32*)&puff->obj.prims;
        *chain = NULL;
        u32 previous = NONE;
        for (u32 index = puff->head; index != NONE; index = d->nextOf[index]) {
            DebrisBit* bit = &d->bits[index];
            bit->life = (s16)(bit->life - step);
            if (bit->life <= 0) {
#ifdef RE_ENHANCEMENTS
                bit->alpha = (s16)(bit->alpha - Frame_Count(bit->fade, g_FrameSteps));
#else
                bit->alpha = (s16)(bit->alpha - bit->fade);
#endif
                if (bit->alpha <= 0) {
                    if (previous == NONE)
                        puff->head = d->nextOf[index];
                    else
                        d->nextOf[previous] = d->nextOf[index];
                    d->freeList[d->freeCount] = (u8)index;
                    d->freeCount++;
                    g_BitsFreed++;
                    continue;
                }
            } else if (bit->colour[3] < 0xFF) {
#ifdef RE_ENHANCEMENTS
                bit->alpha = (s16)(bit->alpha + Frame_Count(bit->fade, g_FrameSteps));
#else
                bit->alpha = (s16)(bit->alpha + bit->fade);
#endif
                if (bit->alpha > 0xFF)
                    bit->alpha = 0xFF;
            }
            bit->colour[3] = (u8)bit->alpha;
            bit->next = *chain;
            *chain = bit;
            previous = index;
        }
        if (*chain != NULL && g_LoopMode != 7) {
            puff->node.next = views->lists[1];
            views->lists[1] = &puff->node;
        }
    }

    const HalVec3* camera = &views->camera->pos;
    f32 y = (f32)((long double)camera->y * RE_GLOBAL(0x0051B954, f32) + d->sheetHeight);
    f32 scale = d->sheetScale;
    f32 x = camera->x, z = camera->z;
    hal_MtxSetScale(&d->sheetData.local, scale, scale, scale);
    hal_MtxAddTranslation(&d->sheetData.local, x, y, z);
    d->sheetNode.next = views->lists[1];
    views->lists[1] = &d->sheetNode;
}
RE_HOOK(0x004D02F0, Debris_Update);
