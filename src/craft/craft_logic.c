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
#define g_LoopFlags      RE_GLOBAL(0x005430F4, u32)
#define g_Unk_543100     RE_GLOBAL(0x00543100, f32)    // seconds since the craft appeared
#define g_Unk_54381c     RE_GLOBAL(0x0054381C, u8)
#define g_LevelData      RE_GLOBAL(0x00544914, RoomLevel*)
#define g_ObjLists       RE_ARRAY(0x005430A8, ObjId)
#define g_HitList        RE_GLOBAL(0x005430EC, ObjId)
#define g_Unk_54c9c0     RE_GLOBAL(0x0054C9C0, u8)     // the falling craft has exploded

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
RE_FUNC(0x004D1680, void, __fastcall, Fx_Unk4D1680, (u8 n));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));
RE_FUNC(0x004EF9E0, void, __thiscall, Players_StopRumble, (Players* p, u32 n));

void __thiscall Players_Reset(Players* p, u32 n);
void __thiscall Players_ApplyCheats(Players* p, s32 n);
void __thiscall Players_Kill(Players* p, u32 n, u32 kind, const void* hit);
void __thiscall Players_SayRandom_48C1E0(Players* p, u32 n);
void __fastcall Craft_Explode(u8* craft);

static inline u8* Players_Vars(const CraftVars* c)
{
    return *(u8* const*)((const u8*)c + 0x6c);
}

// Keeps the quaternion at +68 from growing and takes the axes, the angles and the model from it.
static void Craft_ApplyQuat(u8* v, HalMatrix* m)
{
    HalVec3* fwd = (HalVec3*)(v + 0xc);
    HalVec3* up = (HalVec3*)(v + 0x18);
    HalVec3* right = (HalVec3*)(v + 0x44);
    f32* q = (f32*)(v + 0x68);
    long double inv = 1.0f / __builtin_sqrtl((long double)q[0] * q[0] + (long double)q[1] * q[1] +
                                             (long double)q[2] * q[2] + (long double)q[3] * q[3]);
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
    Craft_ApplyQuat(v, &m);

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
            Craft_ApplyQuat(v, &m);
        }
    }
    if ((CU(0x120) & 0x80000) && !g_Unk_54c9c0) {
        Craft_Explode(v);
        g_Unk_54c9c0 = 1;
        Players_Rumble(p, n, 0xc);
    }
}
RE_HOOK(0x0048C4C0, Players_UpdateDead);
