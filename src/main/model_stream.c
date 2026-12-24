// Model geometry that is loaded by a thread of its own when the model is drawn, and dropped when it has not been drawn
// for a while. Only the display lists stay in memory. Model_LoadPackage never asks for it in the released game, so the
// thread has nothing to do.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "main/model.h"
#include "main/room.h"
#include "main/texpool.h"
#include "main/frame_step.h"

#include <string.h>

// StreamModel.flags
enum { STREAM_LOADED = 1, STREAM_WANTED = 2, STREAM_LOADING = 4 };

typedef struct StreamModel {
    const char* resName;    // +00
    const u16* materials;   // +04 material ids, ends with 0xffff
    ModelDef* def;          // +08
    u16 firstPart;          // +0c
    u16 numParts;           // +0e
    u16 flags;              // +10
    s16 age;                // +12 updates since it was drawn; below 0: waiting
} StreamModel;              // 0x14

// A piece of a resource. Read from offsets and in sizes that are multiples of 8.
typedef struct StreamPart {
    u8  kind;               // +00 0 or 0x80 mesh (0x80: lit), 1 vertices or normals
    u8  skip;               // +01 bytes before the piece
    u16 size;               // +02
    u32 offset;             // +04
    void** dest;            // +08 receives the address
} StreamPart;

#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_Unk_54310c        RE_GLOBAL(0x0054310C, u8)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
#define g_StreamBufferSize  RE_GLOBAL(0x00543D68, u32)
RE_VAR(0x00543D70, u8* [16], g_StreamPages);               // [16] of 0x400 bytes: names and material ids
RE_VAR_DEF(0x00543D70, 0x40, u8* [16], g_StreamPages);
RE_VAR(0x00543DB0, StreamPart* [16], g_StreamParts);       // [16] of 64
RE_VAR_DEF(0x00543DB0, 0x40, StreamPart* [16], g_StreamParts);
RE_VAR(0x00543DF0, StreamModel* [4], g_StreamModels);      // [4] of 64
RE_VAR_DEF(0x00543DF0, 0x10, StreamModel* [4], g_StreamModels);
RE_VAR(0x00543E00, const char*, g_StreamLastName);
RE_VAR_DEF(0x00543E00, 4, const char*, g_StreamLastName);
RE_VAR(0x00543E04, const u16*, g_StreamLastIds);
RE_VAR_DEF(0x00543E04, 4, const u16*, g_StreamLastIds);
#define g_StreamPage        RE_GLOBAL(0x00543E08, u16)
#define g_StreamPagePos     RE_GLOBAL(0x00543E0A, u16)
#define g_StreamNumParts    RE_GLOBAL(0x00543E0C, u16)
#define g_StreamNumModels   RE_GLOBAL(0x00543E0E, u16)
#define g_StreamThread      RE_GLOBAL(0x00543E10, u32)
#define g_StreamModelSize   RE_GLOBAL(0x00543E14, u32)              // bytes of the model added last
RE_VAR(0x00543E18, StreamModel*, g_StreamRequest);   // to be loaded next
RE_VAR_DEF(0x00543E18, 4, StreamModel*, g_StreamRequest);
#define g_StreamRestart     RE_GLOBAL(0x00543E1C, u8)
RE_VAR(0x00543E20, u8*, g_StreamBuffer);
RE_VAR_DEF(0x00543E20, 4, u8*, g_StreamBuffer);
#define g_StreamState       RE_GLOBAL(0x005448F0, u16)              // what the thread is doing, for debugging

RE_FUNC(0x00401BE0, void, __fastcall, Game_Sleep401BE0, (u32 ms));
RE_FUNC(0x0040CF00, void, __fastcall, hal_UncacheObject, (HalObject* object));
RE_FUNC(0x0040D810, u32, __cdecl, hal_Get0x32000, (void));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));

static StreamModel* GetModel(s32 i)
{
    return &g_StreamModels[i / 64][i % 64];
}

static s32 IsNamedObject(const ModelObjectName* names, const HalObject* object)
{
    for (; names->object != NULL; names++) {
        if (names->object == object)
            return 1;
    }
    return 0;
}

static void __cdecl Stream_ThreadProc(void);

void __cdecl Stream_Init(void)
{
    memset(g_StreamPages, 0, sizeof g_StreamPages);
    memset(g_StreamParts, 0, sizeof g_StreamParts);
    memset(g_StreamModels, 0, sizeof g_StreamModels);
    g_StreamLastName = NULL;
    g_StreamLastIds = NULL;
    g_StreamPage = g_StreamPagePos = 0;
    g_StreamNumParts = g_StreamNumModels = 0;
    g_StreamThread = 0;
    g_StreamModelSize = 0;
    g_StreamRequest = NULL;
    RE_GLOBAL(0x00543E1C, u32) = 0;     // g_StreamRestart, with the three bytes behind it
    g_StreamBufferSize = g_StartLevel == 0x14 ? 0x10000 : 0x8400;
    g_StreamBuffer = gsys_malloc(g_StreamBufferSize, 0);
    memset(g_StreamBuffer, 0, g_StreamBufferSize);
    g_StreamThread = gsys_CreateThread(2, 0x1000, 4, Stream_ThreadProc);
}
RE_HOOK(0x004347A0, Stream_Init);

void __cdecl Stream_DeleteThread(void)
{
    gsys_DeleteThread(g_StreamThread);
}
RE_HOOK(0x00434830, Stream_DeleteThread);

void __cdecl Stream_StartThread(void)
{
    gsys_StartThread(g_StreamThread);
}
RE_HOOK(0x00434850, Stream_StartThread);

// Drops the geometry of a model.
static void __fastcall Stream_Unload(StreamModel* s)
{
    Nop_439BA0();
    for (s32 l = 0; l < 5; l++) {
        ModelLod* lod = s->def->lods[l];
        if (lod == NULL)
            continue;
        HalObject** p = lod->objects;
        for (s32 group = 0; group < lod->numNodes; group++, p++) {
            for (; *p != NULL; p++) {
                if (!IsNamedObject(s->def->objectNames, *p))
                    hal_UncacheObject(*p);
            }
            if (l == 4)
                break;
        }
    }
    s->flags &= 0xfff6;
    s->def->flags &= 0x7fff;
    Nop_439BC0();
}
RE_HOOK(0x004351D0, Stream_Unload);

// Asks for the models that have been drawn and drops the one that was not drawn for longest, if for over 20 updates.
void __stdcall Stream_Update(f32 dt)
{
    s32 oldest = 0;
    s32 oldestAge = 0;
    for (s32 i = 0; i < g_StreamNumModels; i++) {
        StreamModel* s = GetModel(i);
        if (s->def->drawCount == 0) {
            if (s->flags & STREAM_LOADED) {
#ifdef RE_ENHANCEMENTS
                s->age += g_FrameTicks;
#else
                s->age++;
#endif
                if (s->age > oldestAge) {
                    oldestAge = s->age;
                    oldest = i;
                }
            } else if ((s->flags & (STREAM_LOADING | STREAM_WANTED)) == STREAM_WANTED) {
                s->flags &= ~STREAM_WANTED;
            }
            continue;
        }
        s->def->drawCount = 0;
        if (!(s->flags & STREAM_LOADED)) {
            if (s->flags & STREAM_WANTED) {
#ifdef RE_ENHANCEMENTS
                s->age -= g_FrameTicks;
#else
                s->age--;
#endif
                if (s->age < -10)
                    g_StreamRequest = s;
                continue;
            }
            s->flags |= STREAM_WANTED;
        }
        s->age = 0;
    }
    if (oldestAge > 20)
        Stream_Unload(GetModel(oldest));
}
RE_HOOK(0x00434870, Stream_Update);

// Drops what is not being drawn and has the thread start over.
void __cdecl Stream_Flush(void)
{
    for (s32 i = 0; i < g_StreamNumModels; i++) {
        StreamModel* s = GetModel(i);
        if (s->age > 1)
            Stream_Unload(s);
    }
    s32 n = g_StreamNumModels;
    for (s32 i = 0; i < n; i++) {
        StreamModel* s = GetModel(i);
        if ((s->flags & STREAM_WANTED) && !(s->flags & STREAM_LOADED))
            g_StreamRequest = s;
    }
    g_StreamRestart = 1;
    if (g_Unk_54310c)
        Game_Sleep401BE0(100);
}
RE_HOOK(0x004349B0, Stream_Flush);

// Quirk: the position only goes back to 0 with a new page.
static u8* PageAlloc(void)
{
    if (g_StreamPages[g_StreamPage] == NULL) {
        g_StreamPages[g_StreamPage] = gsys_malloc(0x400, 0);
        g_StreamPagePos = 0;
    }
    return g_StreamPages[g_StreamPage];
}

static const char* __fastcall Stream_StoreName(const char* name)
{
    s32 size = (s32)strlen(name) + 1;
    if (g_StreamPagePos + size > 0x400)
        g_StreamPage++;
    char* out = (char*)PageAlloc() + g_StreamPagePos;
    g_StreamPagePos += (u16)size;
    hal_MemCopy(out, name, size);
    return out;
}
RE_HOOK(0x00434EA0, Stream_StoreName);

// Returns the last list again if it is the same.
static const u16* __fastcall Stream_StoreIds(const u16* ids)
{
    s32 count = 0;
    while (ids[count] != 0xffff)
        count++;
    count++;
    if (g_StreamLastIds != NULL) {
        s32 i = 0;
        while (i < count && g_StreamLastIds[i] == ids[i])
            i++;
        if (i >= count)
            return g_StreamLastIds;
    }
    if (g_StreamPagePos & 1)
        g_StreamPagePos++;
    u32 size = count * 2;
    if (g_StreamPagePos + size > 0x400)
        g_StreamPage++;
    u16* out = (u16*)(PageAlloc() + g_StreamPagePos);
    g_StreamPagePos += (u16)size;
    hal_MemCopy(out, ids, size);
    g_StreamLastIds = out;
    return out;
}
RE_HOOK(0x00434F80, Stream_StoreIds);

static void __fastcall Stream_AddPart(u8 kind, u32 size, u32 offset, void** dest)
{
    if (g_StreamParts[g_StreamNumParts / 64] == NULL)
        g_StreamParts[g_StreamNumParts / 64] = gsys_malloc(64 * sizeof(StreamPart), 0);
    StreamPart* p = &g_StreamParts[g_StreamNumParts / 64][g_StreamNumParts % 64];
    g_StreamNumParts++;
    p->skip = offset & 7;
    p->offset = offset & ~7u;
    p->kind = kind;
    p->dest = dest;
    p->size = (u16)((p->skip + size + 7) & 0xfff8);
    g_StreamModelSize += p->size;
}
RE_HOOK(0x004350E0, Stream_AddPart);

// Notes where the geometry of all unnamed objects is in the resource and takes it from them. base: the block of the
// models, geomBase: that of the whole resource, which the caller frees. Never called in the released game, and only
// possible with models that are used in place: Package_Build has their geometry in the block that stays.
// Quirk: the numbers of vertices and normals are read behind the object, where the next one's size is; they are
// HalObject.numVerts and numNormals.
void __fastcall Stream_AddModel(ModelDef* def, const char* resName, uintptr_t base, uintptr_t geomBase,
                                const u16* materials)
{
    if (!MODELS_IN_PLACE)
        return;
    g_StreamModelSize = 0;
    if (g_StreamModels[g_StreamNumModels / 64] == NULL)
        g_StreamModels[g_StreamNumModels / 64] = gsys_malloc(64 * sizeof(StreamModel), 0);
    StreamModel* s = GetModel(g_StreamNumModels);
    if (g_StreamLastName != NULL && strcmp(resName, g_StreamLastName) == 0) {
        s->resName = g_StreamLastName;
    } else {
        g_StreamLastName = Stream_StoreName(resName);
        s->resName = g_StreamLastName;
    }
    s->materials = Stream_StoreIds(materials);
    s->def = def;
    s->firstPart = g_StreamNumParts;
    s->flags = 0;
    s->age = 0;
    for (s32 l = 0; l < 5; l++) {
        ModelLod* lod = def->lods[l];
        if (lod == NULL)
            continue;
        HalObject** p = lod->objects;
        for (s32 group = 0; group < lod->numNodes; group++, p++) {
            for (; *p != NULL; p++) {
                HalObject* o = *p;
                if (IsNamedObject(def->objectNames, o))
                    continue;
                // The word before an object is its size, geometry included; after it come the numbers of vertices and
                // normals, 8 bytes each.
                u32 offset = (u32)((uintptr_t)o->prims - geomBase);
                u32 size = ((u32*)o)[-1] - offset - (u32)(base - (uintptr_t)o);
                Stream_AddPart((u8)((o->renderFlags & 0xfc) << 5), size, offset, &o->prims);
                Stream_AddPart(1, ((u16*)(o + 1))[0] * 8, (u32)((uintptr_t)o->verts - geomBase), &o->verts);
                if (o->normals != NULL)
                    Stream_AddPart(1, ((u16*)(o + 1))[1] * 8, (u32)((uintptr_t)o->normals - geomBase), &o->normals);
                o->prims = NULL;
                o->verts = NULL;
                o->normals = NULL;
            }
            if (l == 4)
                break;
        }
    }
    s->numParts = g_StreamNumParts - s->firstPart;
    def->flags = (def->flags & 0x3fff) | MODELF_STREAMED;
    g_StreamNumModels++;
}
RE_HOOK(0x00434AA0, Stream_AddModel);

// The model is needed soon.
void __fastcall Stream_Request(ModelDef* def)
{
    s32 n = g_StreamNumModels;
    for (s32 i = 0; i < n; i++) {
        StreamModel* s = GetModel(i);
        if (s->def != def)
            continue;
        if (s->flags & STREAM_LOADED) {
            s->flags &= 0xa;
            def->flags |= MODELF_LOADED;
        } else {
            s->flags |= STREAM_WANTED;
        }
        return;
    }
}
RE_HOOK(0x00434E10, Stream_Request);

// Reads the geometry into the buffer and builds the display lists from it.
static void __fastcall Stream_Load(StreamModel* s)
{
    Nop_439BA0();
    g_StreamState |= 0x200;
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, s->resName, 0);
    g_StreamState &= ~0x200;
    u8* buf = g_StreamBuffer;
    s32 end = s->firstPart + s->numParts;
    for (s32 i = s->firstPart; i < end; i++) {
        g_StreamState |= 0x400;
        StreamPart* p = &g_StreamParts[i / 64][i % 64];
        gsys_GetData(g_GameThreadId, NULL, slot, p->offset, p->size, buf);
        g_StreamState &= ~0x400;
        *p->dest = buf + p->skip;
        if ((p->kind & 0x3f) == 0) {
            HalMesh* mesh = (HalMesh*)(buf + p->skip);
            u32 lit = (p->kind >> 1) & HALPOLY_LIT;
            u32* poly = (u32*)((uintptr_t)mesh->polys - p->offset + (uintptr_t)buf);
            mesh->polys = poly;
            for (s32 n = (s32)mesh->numPolys; n > 0; n--) {
                poly[0] |= lit;
                poly[2] = (u32)s->materials[poly[2] >> 16] << 16;
                poly = (u32*)((u8*)poly + ((poly[1] >> 22) & 0xfc));
            }
        }
        buf += (p->size + 15) & ~15;
    }
    g_StreamState |= 0x800;
    gsys_UnloadResource(g_GameThreadId, slot);
    g_StreamState &= ~0x800;
    Nop_439BC0();

    for (s32 l = 0; l < 5; l++) {
        ModelLod* lod = s->def->lods[l];
        if (lod == NULL)
            continue;
        HalObject** p = lod->objects;
        for (s32 group = 0; group < lod->numNodes; group++, p++) {
            for (; *p != NULL; p++) {
                HalObject* o = *p;
                if (IsNamedObject(s->def->objectNames, o))
                    continue;
                o->flags |= HALOBJ_CACHE;
                Nop_439BA0();
                hal_CompileObject(o);
                Nop_439BC0();
                o->prims = NULL;
                o->verts = NULL;
                o->normals = NULL;
            }
            if (l == 4)
                break;
        }
    }
}
RE_HOOK(0x00435420, Stream_Load);

// Quirk: a request is only taken when a pass over the models begins; one that comes up during a pass is dropped.
static void __cdecl Stream_ThreadProc(void)
{
    StreamModel* s = g_StreamRequest;
    for (;;) {
        for (s32 i = 0; i < g_StreamNumModels; i++) {
            if (s == NULL) {
                if (g_StreamRestart)
                    break;
                s = GetModel(i);
            }
            if (hal_Get0x32000() > 0xa000 && (s->flags & 0xf) == STREAM_WANTED) {
                s->flags |= STREAM_LOADING;
                g_StreamState |= 0x100;
                Stream_Load(s);
                g_StreamState &= ~0x100;
                s->flags = (s->flags & 0xfff9) | STREAM_LOADED;
                s->def->flags |= MODELF_LOADED;
            }
            s = g_StreamRequest;
            if (s != NULL) {
                s = NULL;
                g_StreamRequest = NULL;
            }
        }
        if (g_LevelHasRooms) {
            Room_StreamStep();
            s = g_StreamRequest;
        }
        if (g_StreamRestart) {
            if (g_LevelHasRooms) {
                Room_StreamStep();
                s = g_StreamRequest;
            }
            g_StreamRestart = 0;
        }
    }
}
RE_HOOK(0x004352C0, Stream_ThreadProc);
