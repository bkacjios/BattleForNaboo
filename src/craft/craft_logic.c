// The life of a player craft: setting up its model, putting it in the level, damage, death and coming back.
// The craft record is a CraftVars; the variables of the craft object (CraftVars + 0x6c) are used by offset.
#include "re/hook.h"
#include "hal/hal.h"
#include "gsys/gsys.h"
#include "main/object.h"
#include "main/model.h"
#include "main/room.h"
#include "main/frame.h"
#include "main/score.h"
#include "main/shadows.h"
#include "gsys/input.h"
#include "musyx/lib.h"
#include "world/l3d.h"
#include "craft/players.h"
#include "ai/ai.h"
#include "craft/secondary.h"
#include "camera/camera.h"
#include "camera/camera_update.h"
#include "weapons/shot.h"
#include "world/level_params.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_InCutscene     RE_GLOBAL(0x005430FC, u8)
#define g_StartDelay     RE_GLOBAL(0x00542D50, f32)
#define g_Unk_543074     RE_GLOBAL(0x00543074, u32)    // cheats
#define g_CheatBits      RE_GLOBAL(0x00543082, u32)    // and more of them
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)    // LOOP_*
#define g_Unk_543100     RE_GLOBAL(0x00543100, f32)    // seconds since the craft appeared
#define g_Unk_54381c     RE_GLOBAL(0x0054381C, u8)
#define g_LevelData      RE_GLOBAL(0x00544914, RoomLevel*)
#define g_ObjLists       RE_ARRAY(0x005430A8, ObjId)
#define g_HitList        RE_GLOBAL(0x005430EC, ObjId)
#define g_Unk_54c9c0     RE_GLOBAL(0x0054C9C0, u8)     // the falling craft has exploded
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_PlayerCraft    RE_ARRAY(0x0054C700, CraftVars*)
#define g_PlayerObjIds   RE_ARRAY(0x0054C708, u32)
#define g_Players        RE_GLOBAL(0x0054C558, Players)
#define g_CraftModelName RE_ARRAY(0x0052B7C0, const char*)     // by craft type
#define g_CraftModelAlt  RE_ARRAY(0x0052B7F0, const char*)     // [2] with the cheat: any level, level 5

#define VF(off)  RE_AT(v + (off), f32)
#define VU(off)  RE_AT(v + (off), u32)
#define VB(off)  RE_AT(v + (off), u8)
#define CF(off)  RE_AT((u8*)c + (off), f32)
#define CU(off)  RE_AT((u8*)c + (off), u32)

RE_FUNC(0x00424D00, u8, __cdecl, gsys_FFStub_424d00, (void));
RE_FUNC(0x00455610, void, __cdecl, Sfx_UpdateListener, (void));
RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayOnCraft, (void* owner, u32 sound));
RE_FUNC(0x00455A60, void, __fastcall, Sfx_AddEmitter, (void* emitter, void* owner, const void* pos, u32 id));
RE_FUNC(0x00487D80, x87_ret, __fastcall, Craft_GetHeight, (u8* vars, WorldHit* out));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x004AA2C0, void, __cdecl, Backdrop_Unk4AA2C0, (void));
RE_FUNC(0x004AA300, void, __cdecl, Backdrop_Unk4AA300, (void));
RE_FUNC(0x00459750, void, __fastcall, Model_SetAlpha, (void* inst, u8 alpha));
RE_FUNC(0x00497090, void, __thiscall, Players_Unk497090, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004D0CC0, void, __fastcall, Fx_Unk4D0CC0, (void* effect, const void* velocity, f32 dt));
RE_FUNC(0x004D0910, u32, __fastcall, Fx_Unk4D0910, (void* inst, u32 unused));
RE_FUNC(0x00496D90, void, __thiscall, Players_Unk496D90, (Players* p, u32 n));
RE_FUNC(0x00505601, void*, __cdecl, crt_new, (u32 size));
RE_FUNC(0x004897E0, void, __thiscall, Players_SetCamDistanceBits, (Players* p, u32 bits));
RE_FUNC(0x00489800, void, __fastcall, Players_SetCameraDistance, (Players* p));
RE_FUNC(0x004EFA30, void, __thiscall, Players_InitRumble, (Players* p, u32 n));
RE_FUNC(0x004D1680, void, __fastcall, Fx_Unk4D1680, (u8 n));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));
RE_FUNC(0x004EF9E0, void, __thiscall, Players_StopRumble, (Players* p, u32 n));

#define g_CraftRecords   RE_ARRAY(0x0054C778, CraftVars)

void __thiscall Players_Remove(Players* p, s32 n);
CraftVars* __thiscall Players_Create(Players* p, u32 n, u32 type);
void __thiscall Players_SetUpModel(Players* p, u32 n);
void __thiscall Players_Respawn(Players* p, u32 n);
void __thiscall Players_Reset(Players* p, u32 n);
void __thiscall Players_ApplyCheats(Players* p, s32 n);
void __thiscall Players_Kill(Players* p, u32 n, u32 kind, const void* hit);
void __thiscall Players_SayRandom_48C1E0(Players* p, u32 n);
void __fastcall Craft_Explode(u8* craft);

static inline u32 FloatBits(f32 x)
{
    union { f32 f; u32 u; } bits = { x };
    return bits.u;
}

static inline u8* Players_Vars(const CraftVars* c)
{
    return *(u8* const*)((const u8*)c + 0x6c);
}

// Keeps the quaternion at +68 from growing and takes the axes, the angles and the model from it.
static inline long double Craft_QuatLengthSq(const u8* v)
{
    const f32* q = (const f32*)(v + 0x68);
    return (long double)q[0] * q[0] + (long double)q[1] * q[1] + (long double)q[2] * q[2] + (long double)q[3] * q[3];
}

static void Craft_ApplyQuat(u8* v, HalMatrix* m, long double lengthSq)
{
    HalVec3* fwd = (HalVec3*)(v + 0xc);
    HalVec3* up = (HalVec3*)(v + 0x18);
    HalVec3* right = (HalVec3*)(v + 0x44);
    f32* q = (f32*)(v + 0x68);
    long double inv = 1.0f / __builtin_sqrtl(lengthSq);
    if (!(inv >= 1.0f)) {
        q[0] = (f32)(inv * q[0]);
        q[1] = (f32)(inv * q[1]);
        q[2] = (f32)(inv * q[2]);
        q[3] = (f32)(inv * q[3]);
    }
    hal_QuatToMtx((const HalQuat*)q, m);
    fwd->x = m->m[2];
    fwd->y = m->m[5];
    fwd->z = m->m[8];
    hal_VecNormalize(fwd);
    up->x = m->m[1];
    up->y = m->m[4];
    up->z = m->m[7];
    hal_VecNormalize(up);
    hal_VecCross(right, up, fwd);
    hal_VecNormalize(right);
    Mtx_GetAngles(m, (HalVec3*)(v + 0x50));
    u8* inst = RE_AT(v + 0x30, u8*);
    if (inst)
        Frame_ToMatrix((HalMatrix*)(RE_AT(inst + 0x1c, u8*) + 4), (const ObjFrame*)v, VF(0x30c));
}

// Takes a node of the craft's model into `slot` and puts it back to its resting matrix.
static void Craft_TakePart(u8* v, const char* name, u32 slot)
{
    ModelNode* def;
    ModelInstNode* node = Model_GetNode(RE_AT(v + 0x30, ModelInst*), name, &def);
    RE_AT(v + 0x2e8 + slot * 4, ModelInstNode*) = node;
    RE_AT(v + 0x2d8 + slot * 4, ModelNode*) = def;
    __builtin_memcpy(RE_AT((u8*)node + 0xc, u8*) + 4, (const u8*)def + 0x14, 0x30);
}

// Finds the parts of the craft's model that the guns move, and the ground below it.
void __thiscall Players_SetUpModel(Players* p, u32 n)
{
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    if (g_LevelHasRooms) {
        HalVec3 pos;
        pos.x = (f32)((long double)VF(0) * 0.1f + g_LevelData->header->origin.x);
        pos.y = (f32)((long double)VF(8) * 0.1f + g_LevelData->header->origin.y);
        pos.z = (f32)(g_LevelData->header->origin.z - (long double)VF(4) * 0.1f);
        s16 room = Room_Find(&pos, 0xffff);
        RE_AT(RE_AT(v + 0x30, u8*) + 0xe, s16) = room;
    }
    static const char* const names[4] = { "gn1", "gn2", "gn3", "gn4" };
    for (s32 i = 0; i < 4; i++) {
        s32 group;
        if (Model_CountLocators(RE_AT(v + 0x30, ModelInst*), names[i], &group))
            VB(0x2d4 + i) = (u8)group;
        else
            VB(0x2d4 + i) = 0xff;
    }
    if (CU(0x118) == 2) {
        Craft_TakePart(v, "GnPrm1", 0);
        Craft_TakePart(v, "GnPrm2", 1);
        Craft_TakePart(v, "GnScdBrl", 2);
    }
    if (CU(0x118) == 8) {
        Craft_TakePart(v, "Barrel_F", 0);
        Craft_TakePart(v, "Side_Gun", 1);
        Craft_TakePart(v, "Turret", 3);
    }
    if (CU(0x118) == 5) {
        Craft_TakePart(v, "GnPrmBrl", 0);
        Craft_TakePart(v, "GnScdBrl", 2);
        Craft_TakePart(v, "GnPrmTrt", 3);
    }
    if (CU(0x118) == 3)
        Craft_TakePart(v, "Gun", 0);
    if (CU(0x118) == 9)
        Craft_TakePart(v, "guns", 0);
    WorldHit hit;
    VF(0x12c) = (f32)Craft_GetHeight(v, &hit);
    *(HalVec3*)(v + 0x120) = hit.normal;
}
RE_HOOK(0x0048AD50, Players_SetUpModel);

// Puts the craft into the other one that the place allows: a level of rooms or one with a ground.
void __fastcall Players_SwitchCraft(u32 n)
{
    CraftVars* c = n < 2 ? g_PlayerCraft[n] : NULL;
    u8* v = Players_Vars(c);
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    union { HalMatrix m; u32 frame[12]; } saved;
    __builtin_memcpy(saved.frame, v, sizeof saved.frame);
    u32 type = CU(0x118);
    HalQuat q = *(HalQuat*)(v + 0x68);
    u32 view = VU(0x340);
    u16 room = RE_AT(RE_AT(v + 0x30, u8*) + 0xe, u16);
    Camera_StopBlend(n);
    Players_Remove(&g_Players, n);
    if (g_LevelHasRooms) {
        if (g_StartLevel == 0x12) {
            for (;;) {
                type++;
                if (type == 10) {
                    type = 11;
                    break;
                }
                if (type >= 12)
                    type = 1;
                else if (type == 6 || type == 4 || type == 11)
                    break;
            }
        } else if (type == 2) {
            type = 3;
        } else {
            type = (type != 3) + 1;
        }
    } else {
        type = CU(0x118) == 1 ? 4 : 1;      // the record has just been cleared, so 1
    }
    Players_Create(&g_Players, n, type);
    u32 id = g_PlayerObjIds[n];
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    v = Players_Vars(c);
    __builtin_memcpy(v, saved.frame, sizeof saved.frame);
    *(HalQuat*)(v + 0x68) = q;
    const f32* k = (const f32*)(v + 0x68);
    Craft_ApplyQuat(v, &saved.m, (long double)k[2] * k[2] + (long double)k[3] * k[3] + (long double)k[0] * k[0] +
                                 (long double)k[1] * k[1]);
    RE_AT(RE_AT(v + 0x30, u8*) + 0xe, u16) = room;
    WorldHit hit;
    VF(0x12c) = (f32)Craft_GetHeight(v, &hit);
    *(HalVec3*)(v + 0x120) = hit.normal;
    VU(0x340) = view;
    Camera_EndCockpit(n);
    Camera_EndTargetView(n);
    Camera_Start(0, VB(0x340), id);         // Quirk: always the first player, also below.
    Sfx_UpdateListener();
    Players_ApplyCheats(&g_Players, 0);
}
RE_HOOK(0x0048C990, Players_SwitchCraft);

// Puts the craft into one of another type where it is.
void __stdcall Players_ChangeCraft(u32 n, u32 type)
{
    CraftVars* c = n < 2 ? g_PlayerCraft[n] : NULL;
    u8* v = Players_Vars(c);
    u8 takenOver = (CU(0x120) & 0x1000000) != 0;
    u32 saved348[12];
    __builtin_memcpy(saved348, v + 0x348, sizeof saved348);
    union { HalMatrix m; u32 frame[12]; WorldHit hit; } saved;
    u16 room = 0xffff;
    __builtin_memcpy(saved.frame, v, sizeof saved.frame);
    HalQuat q = *(HalQuat*)(v + 0x68);
    if (g_LevelHasRooms && VU(0x30))
        room = RE_AT(RE_AT(v + 0x30, u8*) + 0xe, u16);
    u32 view = VU(0x340);
    Camera_StopBlend(n);
    Players_Remove(&g_Players, n);
    Players_Create(&g_Players, n, type);
    u32 id = g_PlayerObjIds[n];
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    v = Players_Vars(c);
    if (!((g_LoopFlags & 0x2000) && g_StartLevel == 3 && CU(0x118) == 9))
        __builtin_memcpy(v, saved.frame, sizeof saved.frame);
    *(HalQuat*)(v + 0x68) = q;
    Craft_ApplyQuat(v, &saved.m, Craft_QuatLengthSq(v));
    if (g_LevelHasRooms) {
        if (room != 0xffff) {
            RE_AT(RE_AT(v + 0x30, u8*) + 0xe, u16) = room;
        } else {
            HalVec3 pos;
            pos.x = (f32)((long double)VF(0) * 0.1f + g_LevelData->header->origin.x);
            pos.y = (f32)((long double)VF(8) * 0.1f + g_LevelData->header->origin.y);
            pos.z = (f32)(g_LevelData->header->origin.z - (long double)VF(4) * 0.1f);
            s16 found = Room_Find(&pos, 0xffff);
            RE_AT(RE_AT(v + 0x30, u8*) + 0xe, s16) = found;
        }
    }
    VF(0x12c) = (f32)Craft_GetHeight(v, &saved.hit);
    *(HalVec3*)(v + 0x120) = saved.hit.normal;
    VU(0x340) = view;
    Sfx_UpdateListener();
    if (takenOver) {
        CU(0x120) |= 0x1800000;
        RE_AT(0x00548A78 + n * 0x310, u32) = id;
    } else {
        Camera_EndCockpit(n);
        Camera_EndTargetView(n);
        Camera_Start(0, VB(0x340), id);
    }
    __builtin_memcpy(v + 0x348, saved348, sizeof saved348);
    Players_ApplyCheats(&g_Players, n);
}
RE_HOOK(0x0048CCF0, Players_ChangeCraft);

// Loads the craft's model and sets up the object of a new craft: shadow, sounds and lists.
void __thiscall Players_CreateObject(Players* p, u32 n, GameObj* obj)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftVars* c2 = n < 2 ? p->craft[n] : NULL;
    u8* v = Players_Vars(c2);
    s32 sound = -1;
    RE_AT((u8*)obj + 4, u8*) = v;
    RE_AT((u8*)obj + 8, u8*) = v;
    Actor_LoadCraftModel((g_Unk_543074 & 0x80000) && CU(0x118) == 2 ? g_CraftModelAlt[g_StartLevel == 5]
                                                                   : g_CraftModelName[CU(0x118)]);
    ModelInst* inst = Model_CreateInst((g_Unk_543074 & 0x80000) && CU(0x118) == 2 ? g_CraftModelAlt[g_StartLevel == 5]
                                                                                 : g_CraftModelName[CU(0x118)], NULL);
    RE_AT(v + 0x30, ModelInst*) = inst;
    RE_AT((u8*)obj + 0xc, ModelInst*) = inst;
    inst = RE_AT(v + 0x30, ModelInst*);
    long double scale = (long double)RE_AT((u8*)inst->def + 0x3c, f32) * 0.008f;
    VF(0x30c) = hal_Rounded(scale);
    if (CU(0x118) == 0xb)
        VF(0x30c) = hal_Rounded(scale * 0.4f);
    if (CU(0x118) == 2 && (g_Unk_543074 & 0x80000))
        VF(0x30c) = hal_Rounded((long double)VF(0x30c) * 1.2f);
    VF(0x310) = (f32)((long double)RE_AT((u8*)inst->def + 0x50, f32) * VF(0x30c));
    List_Insert(g_ObjLists[0], obj);
    List_Insert(g_HitList, obj);
    Obj_SetAiMode(obj, 0);
    VB(0x118) = 1;
    VB(0x119) = 0;
    Players_Unk496D90(p, n);
    VU(0x84) = Fx_Unk4D0910(RE_AT(v + 0x30, void*), 0);
    VU(0x80) = 0;

    // The shadow and the engine sound, by type.
    u8 shadows = g_HasGround || g_LevelHasRooms;
    u32 kind = 0;
    f32 width = 0.0f, length = 0.0f, strength = 1.0f;
    switch (CU(0x118)) {
    case 1:  sound = 1;    kind = 4;  width = length = 2.0f; strength = 0.25f; break;
    case 2:
        if (!shadows)
            break;
        if (g_Unk_543074 & 0x80000) {
            sound = 0x22;
            Shadow* shadow = Shadow_Create(2, 0x3fcccccd, 0x40333333);      // 1.6 by 2.8
            RE_AT(v + 0x80, Shadow*) = shadow;
            RE_AT((u8*)shadow + 0x18, f32) = 0.5f;
            shadow = RE_AT(v + 0x80, Shadow*);
            if (shadow)
                RE_AT((u8*)shadow + 0x10, f32) = 0.25f;
        } else {
            sound = 8;     kind = 5;  width = length = 2.2f; strength = 0.25f;
        }
        break;
    case 3:  sound = 7;    kind = 10; width = length = 1.7f; strength = 0.25f; break;
    case 4:  sound = 0x1c; kind = 0;  width = length = 2.8f; break;
    case 5:
        sound = 9;
        if (shadows)
            VU(0x80) = 0;
        break;
    case 6:  sound = 0x20; kind = 9;  width = length = 4.0f; break;
    case 7:  sound = 0x1b; kind = 12; width = length = 4.0f; break;
    case 8:  sound = 0;    kind = 6;  width = length = 3.9f; strength = 0.25f; break;
    case 9:
        sound = 0x26;
        if (shadows)
            VU(0x80) = 0;
        break;
    case 10: sound = 0x21; kind = 0;  width = length = 2.8f; break;
    case 11: sound = 0xa;  kind = 7;  width = length = 4.5f; break;
    }
    if (shadows && width != 0.0f) {
        Shadow* shadow = Shadow_Create((u8)kind, FloatBits(width), FloatBits(length));
        RE_AT(v + 0x80, Shadow*) = shadow;
        if (shadow)
            RE_AT((u8*)shadow + 0x10, f32) = strength;
    }

    if (!(g_LoopFlags & 0x2000)) {
        Sfx_AddEmitter(v + 0x88, v, v + 0x18, (u32)sound);
        u32 type = CU(0x118);
        if (type == 5 || type == 9) {
            Sfx_AddEmitter(v + 0xd0, v, v + 0x18, type == 5 ? 0x30 : 0x31);
            VU(0x11c) = 0;
            VB(0x119) = 1;
        }
    } else {
        VB(0x118) = 0;
    }
    VU(0x424) = (u32)sound;
}
RE_HOOK(0x0048D120, Players_CreateObject);

// A new craft of a type: clears the record and the variables of the object, picks the tuning and the handler of the
// type, puts the craft into the level and creates its object.
CraftVars* __thiscall Players_Create(Players* p, u32 n, u32 type)
{
    Players_Remove(p, n);
    CraftVars* record = &g_CraftRecords[n];
    p->craft[n] = record;
    __builtin_memset(record, 0, 0x124);
    void* memory = crt_new(0x454);
    *(void**)((u8*)p->craft[n] + 0x6c) = memory;
    u8* v = Players_Vars(p->craft[n]);

    static const u16 zero[] = {
        0x0c, 0x10, 0x18, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c, 0x50, 0x54, 0x58, 0x5c,
        0x60, 0x64, 0x6c, 0x70, 0x74, 0x78, 0x7c, 0x80, 0x84, 0x120, 0x128, 0x12c, 0x130, 0x134, 0x13c, 0x140, 0x144,
        0x148, 0x154, 0x158, 0x160, 0x164, 0x168, 0x16c, 0x170, 0x174, 0x2cc, 0x2d0, 0x300, 0x304, 0x308, 0x314,
        0x318, 0x31c, 0x32c, 0x330, 0x334, 0x338, 0x344, 0x378, 0x384, 0x388, 0x38c, 0x390, 0x398, 0x39c, 0x3a0,
        0x3a4, 0x3a8, 0x3ac, 0x41c, 0x428
    };
    for (u32 i = 0; i < sizeof zero / sizeof zero[0]; i++)
        VU(zero[i]) = 0;
    static const u16 one[] = { 0x14, 0x1c, 0x68, 0x124, 0x138, 0x15c, 0x30c, 0x310, 0x33c, 0x380 };
    for (u32 i = 0; i < sizeof one / sizeof one[0]; i++)
        VF(one[i]) = 1.0f;
    VF(0x34) = 320.0f;
    VB(0x118) = 0;
    VB(0x14c) = 0;
    VB(0x14d) = 0;
    for (s32 i = 0; i < 4; i++) {
        VB(0x2d4 + i) = 0xff;
        VU(0x2d8 + i * 4) = 0;
        VU(0x2e8 + i * 4) = 0;
    }
    VU(0x2f8) = 0xffff;
    VU(0x2fc) = 0xffff;
    VU(0x150) = 6;
    VB(0x37c) = 0;
    VB(0x37d) = 0;
    VB(0x37e) = 0;
    VB(0x394) = 0;
    VB(0x420) = 0;
    VU(0x424) = 0xffffffff;
    VU(0x418) = 0xffffffff;
    VU(0x42c) = 0xffff;
    VU(0x430) = 0xffff;
    VU(0x140) = n;

    // The tuning function and the handler, as the jump table thunks the original stores.
    u32 tune, handler;
    switch (type) {
    case 1:  tune = 0x0040128F; handler = 0x004021DF; break;
    case 2:  tune = g_LevelHasRooms ? 0x00401384 : 0x00402298; handler = 0x00402991; break;
    case 3:  tune = g_LevelHasRooms ? 0x00402A81 : 0x0040284C; handler = 0x00402B80; break;
    case 5:  tune = 0x00401CD0; handler = 0x00402135; break;
    case 6:  tune = 0x00402BE4; handler = 0x0040152D; break;
    case 7:  tune = 0x00402DC4; handler = 0x004018CF; break;
    case 8:  tune = 0x00402E82; handler = 0x0040244B; break;
    case 9:  tune = 0x0040130C; handler = 0x00401F87; break;
    case 10: tune = 0x00401C8F; handler = 0x004016B8; break;
    case 11: tune = 0x004019A1; handler = 0x00402E28; break;
    default: tune = 0x00402E8C; handler = 0x004013FC; break;   // type 4 and anything else
    }
    *(u32*)((u8*)p->craft[n] + 0x11c) = RE_CODE(tune);
    Players_Respawn(p, n);
    ObjId id = Obj_Create((void*)RE_CODE(handler), p->craft[n], 4, 0x64);
    Players_SetUpModel(p, n);
    p->objId[n] = id;
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    *(u32*)(Players_Vars(c) + 0x2f8) = id;
    VU(0x340) = 1;
    c = n < 2 ? p->craft[n] : NULL;
    u8 warned = (c->unk_120 & 0x40) != 0;
    VB(0x420) = warned;
    // Quirk: a player number above 1 reads through a null pointer.
    c = n < 2 ? p->craft[n] : NULL;
    if (c->unk_120 & 0x100)
        Players_SetCamDistanceBits(p, 0x42700000);     // 60.0f
    else
        Players_SetCameraDistance(p);
    Players_InitRumble(p, n);
    return p->craft[n];
}
RE_HOOK(0x0048A580, Players_Create);

// Draws a craft, fading with the camera's distance to it, its trail and its shadow.
void __thiscall Players_Draw(Players* p, u32 n, ModelView* view)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    u8* v = Players_Vars(c);
    f32 fade = (f32)Camera_Get178(n);
    if (!(fade < 0.0f || fade > 0.0f)) {
        Model_FreeSphere(RE_AT(v + 0x30, ModelInst*));
        return;
    }
    if (fade > 1.0f)
        fade = 1.0f;
    Model_SetAlpha(RE_AT(v + 0x30, void*), (u8)(s32)((long double)fade * 255.0f));
    VF(0x33c) = fade;
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    if (CU(0x120) & 0x80000)
        return;
    if (g_StartLevel == 0x12) {
        c = n < 2 ? g_PlayerCraft[n] : NULL;
        if (CU(0x120) & 0x100000)
            return;
    }
    f32 radius = (f32)((long double)VF(0x310) + VF(0x310));
    if (!Model_Draw(view, RE_AT(v + 0x30, ModelInst*), NULL, radius, 3))
        return;
    Players_Unk497090(p, n, RE_AT((u8*)view + 0x290, f32));
    if (VU(0x84))
        Fx_Unk4D0CC0(RE_AT(v + 0x84, void*), v + 0x24, RE_AT((u8*)view + 0x290, f32));
    if (!VU(0x80) || !Camera_Unk44BED0(VU(0x140)))
        return;
    CraftVars* own = n < 2 ? p->craft[n] : NULL;
    u32 flags = RE_AT((u8*)own + 0x120, u32) & 0x40000000;
    u32 room = RE_AT(RE_AT(v + 0x30, u8*) + 0xe, u16);
    Shadow_Project(view, (const ObjFrame*)v, RE_AT(v + 0x80, Shadow*), flags | room, flags == 0x40000000);
}
RE_HOOK(0x0048D700, Players_Draw);

// Puts the craft at a restart point, changing to the point's craft type, and keeps its shield and ammunition.
void __thiscall Players_Restart(Players* p, u32 n, const u8* point)
{
    if (RE_AT(point + 0x64, const u32))
        Players_ChangeCraft(n, RE_AT(point + 0x64, const u32));
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    u32 shield = VU(0x34);
    u8 warned = VB(0x420);
    u32 ammo = VU(0x150);
    Players_Reset(p, n);
    VU(0x34) = shield;
    VU(0x150) = ammo;
    VB(0x420) = warned;
    CU(0x120) = warned ? CU(0x120) | 0x40 : CU(0x120) & ~0x40u;
    VU(0x334) = CU(0x9c);
    VU(0x338) = CU(0x98);
    HalMatrix m;
    Frame_SetRotation((ObjFrame*)v, RE_AT(point + 0x1c, const f32), RE_AT(point + 0x20, const f32),
                      RE_AT(point + 0x24, const f32));
    Frame_ToMatrix(&m, (const ObjFrame*)v, 1.0f);
    *(HalVec3*)v = *(const HalVec3*)(point + 0x10);
    HalVec3* fwd = (HalVec3*)(v + 0xc);
    HalVec3* up = (HalVec3*)(v + 0x18);
    fwd->x = m.m[2];
    fwd->y = m.m[5];
    fwd->z = m.m[8];
    hal_VecNormalize(fwd);
    up->x = m.m[1];
    up->y = m.m[4];
    up->z = m.m[7];
    hal_VecNormalize(up);
    hal_QuatFromMtx(&m, (HalQuat*)(v + 0x68));
    union { HalMatrix m; WorldHit hit; } work;
    Craft_ApplyQuat(v, &work.m, Craft_QuatLengthSq(v));
    Hud_Reset();
    VF(0x12c) = (f32)Craft_GetHeight(v, &work.hit);
    *(HalVec3*)(v + 0x120) = work.hit.normal;
    Secondary_StopAll();
    Secondary_InitFromConfig(0, 0);
    Sfx_UpdateListener();
    Fx_Unk4D1680(0);
}
RE_HOOK(0x0048D9C0, Players_Restart);

// Where a gun of the craft is, with the craft's velocity. 0xff: the craft itself.
void __fastcall Craft_GetGunFrame(CraftVars* c, u32 gun, ObjBody* out)
{
    u8* v = Players_Vars(c);
    s32 locator = gun == 0xff ? 0xff : RE_AT(v + 0x2d4 + gun, u8);
    if (locator == 0xff) {
        __builtin_memcpy(out, v, 0x30);
    } else {
        Model_GetLocatorFrameEx(RE_AT(v + 0x30, ModelInst*), NULL, 0, &locator, (ObjFrame*)out, NULL, 0);
        out->vel = *(const HalVec3*)(v + 0x24);
    }
    if (CU(0x120) & 0x2000) {
        HalMatrix m;
        HalVec3 pos, angles;
        Frame_ToMatrix(&m, &out->frame, 1.0f);
        Mtx_ToEuler(&m, &pos, &angles);
        Mtx_FromEuler(&m, angles.x, -VF(0x2cc), angles.z);
        Frame_FromMatrix(&out->frame, &m);
        Frame_Orthonormalize(&out->frame);
    }
}
RE_HOOK(0x0048DEB0, Craft_GetGunFrame);

// Where the secondary weapon fires from.
void __fastcall Craft_GetSecondaryFrame(CraftVars* c, ObjBody* out)
{
    u32 type = CU(0x118);
    if (type != 2 && type != 8 && type != 5 && type != 3 && type != 9) {
        __builtin_memcpy(out, Players_Vars(c), 0x30);
        return;
    }
    u32 gun;
    if (type != 8 && (type != 5 || Secondary_IsBusy(0)) && CU(0x118) != 3)
        gun = 2;
    else
        gun = CU(0x118) == 5 ? 3 : 0;
    Craft_GetGunFrame(c, gun, out);
    if (CU(0x118) != 8 && CU(0x118) != 5)
        out->frame.pos = *(const HalVec3*)Players_Vars(c);
}
RE_HOOK(0x0048DFF0, Craft_GetSecondaryFrame);

// The upgrades a craft has, from the bonus cheats: one bit each in Players.unk_13c, with a factor in unk_140.
void __thiscall Players_ApplyUpgrades(Players* p, u32 n)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    u8* v = Players_Vars(c);
    f32* row = p->unk_140[n];
    u8 bits = (u8)g_CheatBits;
    if (bits & 1) {
        row[0] = 1.3f;
        p->unk_13c |= 1;
    }
    switch (CU(0x110)) {
    case 2:
        if ((g_CheatBits & 4) || (g_Unk_543074 & 0x800000)) {
            row[6] = 1.0f;
            p->unk_13c |= 0x40;
            CU(0x110) = 3;
        } else if ((g_CheatBits & 2) || (g_Unk_543074 & 0x2000000)) {
            row[2] = 1.0f;
            p->unk_13c |= 4;
        }
        break;
    case 5:
        if ((g_CheatBits & 0x20) || (g_Unk_543074 & 0x1000000)) {
            row[8] = 1.0f;
            p->unk_13c |= 0x100;
            CU(0x110) = 9;
        } else if ((g_CheatBits & 0x10) || (g_Unk_543074 & 0x800000)) {
            row[7] = 1.0f;
            p->unk_13c |= 0x80;
            CU(0x110) = 8;
        } else if ((g_CheatBits & 8) || (g_Unk_543074 & 0x2000000)) {
            row[3] = 1.0f;
            p->unk_13c |= 8;
        }
        break;
    case 4:
    case 10:
        if ((g_CheatBits & 0x40) || (g_Unk_543074 & 0x200000)) {
            row[4] = 1.0f;
            p->unk_13c |= 0x10;
        }
        break;
    }
    if ((g_CheatBits & 0x80) || (g_Unk_543074 & 0x80000000)) {
        row[1] = 1.0f;
        p->unk_13c |= 2;
        long double shield = (long double)CF(0xec) * 1.1f;
        CF(0xec) = (f32)shield;
        VF(0x34) = (f32)shield;
    }
    if ((g_CheatBits & 0x100) || (g_Unk_543074 & 0x100000)) {
        row[9] = 0.85f;
        p->unk_13c |= 0x200;
    }
    if (g_Unk_543074 & 0x8000) {
        c->unk_E8 <<= 1;
        VU(0x150) = c->unk_E8;
    }
}
RE_HOOK(0x0048B200, Players_ApplyUpgrades);

// Takes a craft out of play: its force feedback, sounds and place in the object lists.
void __thiscall Players_Suspend(Players* p, u32 n)
{
    if (n >= 2 || !p->craft[n])
        return;
    u8* v = Players_Vars(p->craft[n]);
    Players_StopRumble(p, 0);
    gsys_FFStopAll(0);
    if (VB(0x118)) {
        sndRemoveEmitter((SND_EMITTER*)(v + 0x88));
        VB(0x118) = 0;
    }
    if (VB(0x119)) {
        sndRemoveEmitter((SND_EMITTER*)(v + 0xd0));
        VB(0x119) = 0;
    }
    Secondary_StopAll();
    GameObj* obj = Obj_Get(VU(0x2f8));
    List_Remove(g_ObjLists[0], obj);
    List_Remove(g_HitList, obj);
}
RE_HOOK(0x0048B4F0, Players_Suspend);

// Puts it back.
void __thiscall Players_Resume(Players* p, u32 n)
{
    if (n >= 2 || !p->craft[n])
        return;
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    if (!VB(0x118) && VU(0x424) != 0xffffffff) {
        Sfx_AddEmitter(v + 0x88, v, v + 0x18, VU(0x424));
        VB(0x118) = 1;
    }
    if (!VB(0x119) && (CU(0x118) == 5 || CU(0x118) == 9)) {
        Sfx_AddEmitter(v + 0xd0, v, v + 0x18, CU(0x118) == 5 ? 0x30 : 0x31);
        VU(0x11c) = 0;
        VB(0x119) = 1;
    }
    gsys_FFStub_424d00();
    GameObj* obj = Obj_Get(VU(0x2f8));
    List_Insert(g_ObjLists[0], obj);
    List_Insert(g_HitList, obj);
    if (VU(0x30))
        Fx_Unk4D1680(0);
    VU(0x78) = CU(0x70);
    f32 speed = VF(0x78);
    HalVec3 dir = *(HalVec3*)(v + 0xc);
    VF(0x24) = (f32)((long double)speed * dir.x);
    VF(0x28) = (f32)((long double)speed * dir.y);
    VF(0x2c) = (f32)((long double)speed * dir.z);
}
RE_HOOK(0x0048B5B0, Players_Resume);

// The variables of a craft as it first appears.
void __thiscall Players_Reset(Players* p, u32 n)
{
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    ControlParams* control = &p->control[n];
    ControlParams_SetCraft(control);
    if (c->tune)
        ((void (__fastcall*)(CraftVars*))c->tune)(c);
    RE_ARRAY(0x0054CA38, u32)[n] = 0;
    ControlParams_InitForCraft(control, 0);
    if (CU(0x120) & 8)
        control->unk_48 = 0;
    if (CU(0x118) == 1)
        control->unk_74 = 0.15f;

    static const u16 zero[] = {
        0x0c, 0x10, 0x18, 0x20, 0x24, 0x28, 0x2c, 0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c, 0x50, 0x54, 0x58, 0x5c, 0x60,
        0x64, 0x6c, 0x70, 0x74, 0x78, 0x7c, 0x120, 0x128, 0x12c, 0x130, 0x134, 0x13c, 0x140, 0x144, 0x148, 0x154,
        0x158, 0x160, 0x164, 0x168, 0x16c, 0x170, 0x174, 0x2cc, 0x2d0, 0x300, 0x304, 0x308, 0x314, 0x318, 0x31c,
        0x32c, 0x330, 0x334, 0x338, 0x344, 0x378, 0x384, 0x388, 0x38c, 0x390, 0x398, 0x39c, 0x3a0, 0x3a4, 0x3a8,
        0x3ac, 0x428
    };
    for (u32 i = 0; i < sizeof zero / sizeof zero[0]; i++)
        VU(zero[i]) = 0;
    static const u16 one[] = { 0x14, 0x1c, 0x68, 0x124, 0x138, 0x15c, 0x33c, 0x380 };
    for (u32 i = 0; i < sizeof one / sizeof one[0]; i++)
        VF(one[i]) = 1.0f;
    VF(0x34) = 320.0f;
    VB(0x14c) = 0;
    VB(0x14d) = 0;
    VU(0x2fc) = 0xffff;
    VU(0x150) = 6;
    VB(0x37c) = 0;
    VB(0x394) = 0;
    VB(0x420) = 0;
    VU(0x42c) = 0xffff;
    VU(0x430) = 0xffff;

    VU(0x34) = CU(0xec);
    VU(0x150) = c->unk_E8;
    Players_ApplyUpgrades(p, n);
    Sfx_UpdateListener();
}
RE_HOOK(0x0048B710, Players_Reset);

// Puts the craft at the start of the level, or where it was saved, and starts everything that goes with it.
void __thiscall Players_Respawn(Players* p, u32 n)
{
    Players_Reset(p, n);
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    VU(0x334) = CU(0x9c);
    VU(0x338) = CU(0x98);

    HalMatrix m;
    const u8* start = NULL;
    if (p->unk_1a0[n] == 0) {
        start = (const u8*)L3d_FindByName("player_StartPosition");
        if (start) {
            *(HalVec3*)v = *(const HalVec3*)(start + 0x10);
            Frame_SetRotation((ObjFrame*)v, RE_AT(start + 0x1c, const f32), RE_AT(start + 0x20, const f32),
                              RE_AT(start + 0x24, const f32));
            Frame_ToMatrix(&m, (const ObjFrame*)v, 1.0f);
            RE_AT((u8*)p + 0x134, u32) = RE_AT(start + 0x64, const u32);
            RE_AT((u8*)p + 0x138, u32) = RE_AT(start + 0x68, const u32);
        }
    }
    if (!start) {
        const u8* saved = (const u8*)p->unk_1a0[n];
        if (saved) {
            *(HalVec3*)v = *(const HalVec3*)(saved + 0x10);
            saved = (const u8*)p->unk_1a0[n];
            Frame_SetRotation((ObjFrame*)v, RE_AT(saved + 0x1c, const f32), RE_AT(saved + 0x20, const f32),
                              RE_AT(saved + 0x24, const f32));
        } else {
            VF(0) = 0.0f;
            VF(4) = -10.0f;
            VF(8) = 0.0f;
            VF(0xc) = 0.0f;
            VF(0x10) = 0.0f;
            VF(0x14) = 1.0f;
            VF(0x18) = 0.0f;
            VF(0x1c) = 1.0f;
            VF(0x20) = 0.0f;
            p->unk_134 = -255.0f;
            p->unk_138 = 99999.0f;
        }
        Frame_ToMatrix(&m, (const ObjFrame*)v, 1.0f);
    }

    if (g_HasGround && (CU(0x120) & 8)) {
        long double h;
        if (CU(0x120) & 0x100)
            h = Terrain_Height2(NULL, VF(0), VF(8));
        else
            h = Ground_Height((const HalVec3*)v, 0xffff, NULL);
        VF(4) = (f32)(h - ((long double)CF(0xf4) + 1.0f));
    }
    hal_QuatFromMtx(&m, (HalQuat*)(v + 0x68));
    Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));

    if (VU(0x30)) {
        Players_SetUpModel(p, n);
        Hud_Reset();
        WorldHit hit;
        VF(0x12c) = (f32)Craft_GetHeight(v, &hit);
        *(HalVec3*)(v + 0x120) = hit.normal;
        Fx_Unk4D1680(0);
    }
    if (!g_LevelHasRooms)
        VF(0x3a4) = 5.0f;
    else
        VF(0x3a4) = 0.0f;
    g_Unk_543100 = 0.0f;
    Camera_EndCockpit(n);
    Camera_EndTargetView(n);
    Secondary_InitFromConfig(0, 0);
    Callouts_Init((Callouts*)p);
    RE_AT((u8*)p + 0x10, u32) = 0;
    RE_AT((u8*)p + 0x14, u32) = 0xffffffff;
    Sfx_UpdateListener();
    for (s32 i = 0; i < 5; i++)
        __builtin_memset(v + 0x3b4 + i * 0x14, 0, 0x10);
    Players_ApplyCheats(p, n);
}
RE_HOOK(0x0048BA20, Players_Respawn);

// A hit on a player craft: the shield goes down, and at nothing it dies.
void __thiscall Players_Damage(Players* p, u32 n, DamageMsg* msg)
{
    if (!(g_Unk_543100 > 2.5f) || GameLoop_IsEnding())
        return;
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftVars* c2 = n < 2 ? p->craft[n] : NULL;
    u8* v = Players_Vars(c2);
    if ((g_LoopFlags & 0x4000) || g_InCutscene)
        return;
    if (CU(0x120) & (0x800000 | 0x100000 | 0x80000))
        return;
    if (!(VF(0x34) >= 0.0f)) {
        Players_Kill(p, 0, 0, NULL);        // Quirk: always the first player.
        return;
    }
    VF(0x34) = (f32)(VF(0x34) - (long double)(s32)msg->damage);
    const ShotHit* hit = msg->hit;
    if (hit && msg->kind >= 0xe && !(VF(0x78) < CF(0x78))) {
        if (hit->kind == 2) {
            msg->sound = 0x63;
            Players_Rumble(p, n, 7);
        } else if (hit->kind == 4) {
            Players_Rumble(p, n, 7);
            msg->sound = 0x63;
        }
    }
    if (msg->damage == 0)
        return;
    if (msg->kind < 0xe) {
        msg->sound = 0x67;
        Players_Rumble(p, n, msg->kind == 6 ? 7 : 0);
    }
    if (msg->kind == 0x11)
        msg->sound = 0x64;
    else if (msg->kind == 0xf)
        msg->sound = 0x62;

    if (!(VF(0x34) > 0.0f)) {
        hit = msg->hit;
        if (hit) {
            if ((CU(0x120) & 4) && hit->kind == 2) {
                Players_Kill(p, n, 2, hit);
                return;
            }
            if (g_HasGround && (CU(0x120) & 8) && hit->kind == 3) {
                Players_Kill(p, n, 3, hit);
                return;
            }
        }
        if ((long double)VF(0x12c) - VF(4) > CF(0xfc))
            Players_Kill(p, n, 1, hit);
        else
            Players_Kill(p, n, 0, NULL);
        return;
    }
    if (VB(0x420)) {
        long double left = (long double)VF(0x34) / CF(0xec);
        if (!(left >= 0.25f)) {
            Callouts_SayOnce((Callouts*)p, 0x34a, 0);
            Callouts_SayOnce((Callouts*)p, 0x1cb, 1);
            VB(0x420) = 0;
            CU(0x120) &= ~0x40u;
        } else if (!(left >= 0.5f)) {
            Callouts_SayOnce((Callouts*)p, 0x1ca, 1);
        }
    }
}
RE_HOOK(0x0048BE50, Players_Damage);

// The craft dies. kind: 0 at once, 1 it falls first, 2 against scenery, 3 on the ground.
void __thiscall Players_Kill(Players* p, u32 n, u32 kind, const void* hit)
{
    Backdrop_Unk4AA2C0();
    Backdrop_Unk4AA300();
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    VB(0x394) = (u8)kind;
    CU(0x120) |= 0x100000;
    g_Unk_54c9c0 = 0;
    if (kind == 0 || kind == 2) {
        CU(0x120) |= 0x80000;
        ShadowObj_CreateFading(3, VF(0), VF(8), 0x40800000, 0x40800000, 0.2f);
    }
    Craft_Explode(v);
    CF(0x10c) = 3.0f;
    if (!g_LevelHasRooms) {
        Camera_StartWatch(n, VU(0x2f8), kind, hit);
    } else {
        VU(0x24) = VU(0x28) = VU(0x2c) = 0;
        VU(0x5c) = VU(0x60) = VU(0x64) = 0;
    }
    if (kind == 3)
        VU(0x24) = VU(0x28) = VU(0x2c) = 0;
    Players_SayRandom_48C1E0(p, n);
    Secondary_StopAll();
}
RE_HOOK(0x0048C2B0, Players_Kill);

// What a dead craft does: falls, explodes, and in the end comes back if there are lives left.
void __thiscall Players_UpdateDead(Players* p, u32 n, f32 dt)
{
    if (p->unk_1b8[n] == 0)
        return;
    CraftVars* c = p->craft[n];
    u8* v = Players_Vars(c);
    long double t = (long double)CF(0x10c) - dt;
    CF(0x10c) = (f32)t;
    if (!(t > 0.0f)) {
        if (!(g_Unk_543074 & 0x4000))
            p->unk_1b8[n]--;
        g_Unk_54381c--;
        if (p->unk_1b8[n] == 0) {
            GameLoop_RequestEnd(0);
            return;
        }
        Players_Respawn(p, n);
        if (!g_LevelHasRooms)
            Camera_EndWatch(n);
        Camera_Start(n, VB(0x340), VU(0x2f8));
        g_StartDelay = 1.0f;
        Callouts_Init((Callouts*)p);
        VB(0x420) = (CU(0x120) & 0x40) != 0;
        return;
    }
    if (g_LevelHasRooms) {
        if (!(CU(0x120) & 0x80000)) {
            CF(0x10c) = 2.0f;
            CU(0x120) |= 0x80000;
        }
    } else if (VB(0x394) == 1 && !(CU(0x120) & 0x80000)) {
        Players_Rumble(p, n, 0xb);
        if (!((long double)Ground_Height((const HalVec3*)v, 0xffff, NULL) - VF(4) >= 2.0f)) {
            CF(0x10c) = 2.0f;
            VU(0x24) = VU(0x28) = VU(0x2c) = 0;
            CU(0x120) |= 0x80000;
            WorldHit hit;
            VF(4) = (f32)Ground_Height((const HalVec3*)v, RE_AT(RE_AT(v + 0x30, u8*) + 0xe, u16), &hit);
            if (hit.unk_00 == 3) {
                Sfx_PlayOnCraft(v, 0x64);
            } else {
                Sfx_PlayOnCraft(v, 0x62);
                if (!g_Unk_54c9c0)
                    ShadowObj_CreateFading(3, VF(0), VF(8), 0x40800000, 0x40800000, 0.2f);
            }
        } else {
            HalQuat spin, turned;
            CF(0x10c) = 10.0f;
            VF(0x28) = (f32)((long double)dt * 100.0f + VF(0x28));
            VF(0) = (f32)((long double)dt * VF(0x24) + VF(0));
            VF(4) = (f32)((long double)dt * VF(0x28) + VF(4));
            VF(8) = (f32)((long double)dt * VF(0x2c) + VF(8));
            hal_QuatFromAxisIndex(&spin, 2, (f32)((long double)dt * 90.0f));
            hal_QuatMul((const HalQuat*)(v + 0x68), &spin, &turned);
            *(HalQuat*)(v + 0x68) = turned;
            HalMatrix m;
            Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));
        }
    }
    if ((CU(0x120) & 0x80000) && !g_Unk_54c9c0) {
        Craft_Explode(v);
        g_Unk_54c9c0 = 1;
        Players_Rumble(p, n, 0xc);
    }
}
RE_HOOK(0x0048C4C0, Players_UpdateDead);
