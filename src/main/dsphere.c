// The sphere objects with models "dsphere" and "dsphit": their pool and the functions that change them.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/object.h"
#include "main/dsphere.h"

#define g_DsphereModel     RE_GLOBAL(0x00559958, u8*)
#define g_DspherePool      RE_GLOBAL(0x00559954, u8*)
#define g_SlotTimes        RE_ARRAY(0x005597D0, DsphereHit)

// Obj handlers are compared by address, so the original's thunk stays the handler.
#define DSPHERE_HANDLER    RE_CODE(0x00402536)

RE_FUNC(0x00431100, void, __fastcall, Model_LoadPackage,
        (const char* name, const f32* tint, u32 flags, u32 set1, u32 clear1, u32 set2, u32 clear2));
RE_FUNC(0x00432660, u8*, __fastcall, Model_Find, (const char* name));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject * obj));

// Takes the first free one of the six slots.
void __fastcall Dsphere_AddHit(u32 id)
{
    for (s32 i = 0; i < 6; i++) {
        if (!(g_SlotTimes[i].time >= 0.0f)) {
            g_SlotTimes[i].time = 0.0f;
            g_SlotTimes[i].id = id;
            g_SlotTimes[i].unk_08 = 0xFFFFFFFF;
            return;
        }
    }
}
RE_HOOK(0x004DDB60, Dsphere_AddHit);

void __cdecl Dsphere_Init(void)
{
    Model_LoadPackage("feds/dsphere", NULL, 1, 0x100000, 0, 0, 0);
    g_DsphereModel = Model_Find("dsphere");
    *(u32*)(g_DsphereModel + 0x64) = 0;
    u8* hit = Model_Find("dsphit");
    g_DspherePool = gsys_malloc(4 * 0xA8, 0);
    u8* e = g_DspherePool;
    for (s32 i = 0; i < 4; i++, e += 0xA8) {
        __builtin_memset(e, 0, 0xA8);
        *(u8**)(e + 0xC) = e + 0x10;
        *(u8**)(e + 0x10) = e + 0x44;
        *(u32*)(e + 0x48) = *(u32*)(*(u8**)(hit + 0x18) + 4);
        *(u32*)(e + 0x4C) = 4;
        *(u32*)(e + 0x50) = 1;
        hal_ClearObjectViewFlags((HalObject*)(e + 0x44));
    }
}
RE_HOOK(0x004DDD90, Dsphere_Init);

ObjId __thiscall Dsphere_Create(ObjId parent, u32 arg)
{
    GameObj* obj = Obj_Get(parent);
    if (obj == NULL)
        return 0xFFFF;
    DsphereParams p;
    p.unk_00 = 0xFFFF;
    p.parent = parent;
    p.arg = arg;
    return Obj_Create((void*)(uintptr_t)DSPHERE_HANDLER, &p, 4, (u8)(obj->priority + 1));
}
RE_HOOK(0x004DDE60, Dsphere_Create);

// The state of the sphere, or NULL if id is not one.
static u8* Dsphere_Get(ObjId id)
{
    if (id == 0xFFFF)
        return NULL;
    GameObj* obj = Obj_Get(id);
    if (obj == NULL || (uintptr_t)obj->handler != DSPHERE_HANDLER)
        return NULL;
    return obj->mem;
}

void __fastcall Dsphere_SetPos(ObjId id, const HalVec3* pos)
{
    u8* d = Dsphere_Get(id);
    if (d != NULL)
        *(HalVec3*)(d + 0xA8) = *pos;
}
RE_HOOK(0x004DDED0, Dsphere_SetPos);

void __fastcall Dsphere_SetFlag8(ObjId id)
{
    u8* d = Dsphere_Get(id);
    if (d != NULL)
        d[0xE9] = (u8)((d[0xE9] & ~0x10) | 8);
}
RE_HOOK(0x004DDF20, Dsphere_SetFlag8);

void __fastcall Dsphere_SetFlag10(ObjId id)
{
    u8* d = Dsphere_Get(id);
    if (d != NULL)
        d[0xE9] = (u8)((d[0xE9] & ~8) | 0x10);
}
RE_HOOK(0x004DDF60, Dsphere_SetFlag10);

void __fastcall Dsphere_SetUnkEC(ObjId id, u16 value)
{
    u8* d = Dsphere_Get(id);
    if (d != NULL)
        *(u16*)(d + 0xEC) = value;
}
RE_HOOK(0x004DDFA0, Dsphere_SetUnkEC);

u8 __fastcall Dsphere_IsState2Or3(ObjId id)
{
    u8* d = Dsphere_Get(id);
    return d != NULL && (d[0xE8] == 3 || d[0xE8] == 2);
}
RE_HOOK(0x004DDFE0, Dsphere_IsState2Or3);

void __thiscall Dsphere_SetValue(ObjId id, u32 value)
{
    u8* d = Dsphere_Get(id);
    if (d != NULL) {
        *(u32*)(d + 0x108) = value;
        d[0xC] |= 0x10;
    }
}
RE_HOOK(0x004DE020, Dsphere_SetValue);
