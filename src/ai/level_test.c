// An unused test object of the level handlers: a "mikes_cube" model that rolls with gravity and bounces, and a
// thunk that sits among the sound functions.
#include "ai/level_test.h"
#include "gsys/gsys.h"
#include "main/model.h"
#include "main/object.h"
#include "main/room.h"
#include "sound/sound.h"
#include "world/move.h"

#define g_ObjLists          RE_ARRAY(0x005430A8, ObjId)
#define g_HitList           RE_GLOBAL(0x005430EC, ObjId)
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)     // +0x6c the variables of the craft object
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_LevelData         RE_GLOBAL(0x00544914, u8* P32* P32)   // +0 header: +0x40 the origin
#define g_TestAnimFrame     RE_GLOBAL(0x00549390, f32)
#define g_TestAnimStarted   RE_GLOBAL(0x00549394, u8)
#define g_TestAnimTimer     RE_GLOBAL(0x00549398, f32)

RE_FUNC(0x004A4220, x87_ret, __fastcall, Anim_Get20, (const void* inst));
RE_FUNC(0x004A4250, x87_ret, __fastcall, Anim_Get24, (const void* inst));
RE_FUNC(0x004A3D70, void, __thiscall, Anim_Pose, (void* inst, f32 time, f32 next, f32 blend));

typedef struct TestCube {
    ObjBody body;               // +00
    ModelInst* P32 inst;            // +30
    u8  unk_34;
    u32 unk_38;                 // +38
    f32 unk_3c;                 // +3c
} TestCube;                     // 0x40

void __cdecl Sound_StopAmbientThunk(void)
{
    Sound_StopAmbient();
}
RE_HOOK(0x00455E90, Sound_StopAmbientThunk);

s32 __fastcall TestCube_Handler(GameObj* obj, s32 msg, void* data)
{
    TestCube* cube = obj->mem;
    switch ((u16)msg) {
    case MSG_CREATE: {
        cube = gsys_malloc(sizeof(TestCube), 0);
        obj->mem = cube;
        cube->body.frame.fwd = (HalVec3){ 0.0f, 0.0f, 1.0f };
        cube->body.frame.up = (HalVec3){ 0.0f, 1.0f, 0.0f };
        cube->body.frame.pos = **(const HalVec3* P32*)(g_PlayerCraft[0] + 0x6c);
        cube->body.vel = (HalVec3){ 0.0f, 0.0f, 0.0f };
        cube->unk_34 = 0;
        cube->unk_38 = 0;
        cube->unk_3c = 100.0f;
        cube->body.frame.pos.z -= 8.0f;
        cube->body.frame.pos.y -= 1.0f;
        obj->frame = &cube->body.frame;
        cube->inst = Model_CreateInst("mikes_cube", NULL);
        obj->inst = cube->inst;
        RE_AT((u8*)cube->inst + 0x48, HalVec3) = cube->body.frame.pos;
        if (g_LevelHasRooms) {
            HalVec3 s = *(const HalVec3*)Model_GetBoundingSphere(cube->inst);
            const u8* header = *g_LevelData;
            HalVec3 at;
            at.x = hal_Rounded((long double)s.x * 0.1f + RE_AT(header + 0x40, f32));
            at.y = hal_Rounded((long double)s.z * 0.1f + RE_AT(header + 0x44, f32));
            at.z = hal_Rounded((long double)RE_AT(header + 0x48, f32) - (long double)s.y * 0.1f);
            cube->inst->unk_0e = (u16)Room_Find(&at, 0);
        }
        List_Insert(g_ObjLists[1], obj);
        List_Insert(g_HitList, obj);
        break;
    }
    case MSG_DESTROY:
        Model_FreeInst(cube->inst);
        break;
    case 3: {
        cube->body.vel.y += 1.0f;
        const f32* dt = data;
        Body_MoveColliding((void*)(uintptr_t)obj->id, cube->inst, &cube->body, *dt, 1.8f);
        if (!(g_TestAnimStarted & 1)) {
            g_TestAnimStarted |= 1;
            g_TestAnimFrame = hal_Rounded(Anim_Get20(cube->inst));
        }
        Anim_Pose(cube->inst, g_TestAnimFrame, 0.0f, 0.0f);
        long double t = (long double)g_TestAnimTimer + 0.02f;
        g_TestAnimTimer = hal_Rounded(t);
        if (t > 1.0f)
            g_TestAnimTimer = 0.0f;
        g_TestAnimFrame = hal_Rounded((long double)*dt * 24.0f + g_TestAnimFrame);
        if (!(Anim_Get24(cube->inst) > g_TestAnimFrame))
            g_TestAnimFrame = hal_Rounded(Anim_Get20(cube->inst));
        break;
    }
    case 5:
        cube->body.vel = *(const HalVec3*)((const u8*)data + 0xc);
        cube->body.vel.x *= 0.2f;
        cube->body.vel.y *= 0.2f;
        cube->body.vel.z *= 0.2f;
        cube->body.vel.y = -10.0f;
        break;
    }
    return 1;
}
RE_HOOK(0x00456D40, TestCube_Handler);
