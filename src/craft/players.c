// The object holding the two players, with its helpers for the camera and the angles.
#include "re/hook.h"
#include "main/controller.h"
#include "craft/players.h"
#include "craft/craft_vars.h"
#include "world/move.h"

#define g_LevelHasRooms    RE_GLOBAL(0x00542D35, u8)
#define g_HasGround        RE_GLOBAL(0x0054310C, u8)
#define g_PlayerCraft       RE_ARRAY(0x0054C700, u8* P32)            // one per player
#define g_StartLevel       RE_GLOBAL(0x00542D34, u8)
#define g_Unk_543074       RE_GLOBAL(0x00543074, u32)
#define g_Unk_543120       RE_GLOBAL(0x00543120, const u16* P32)    // height map: width, depth
#define g_Unk_543128       RE_GLOBAL(0x00543128, f32)           // map units in x
#define g_Unk_543130       RE_GLOBAL(0x00543130, f32)           // and in z
#define g_Unk_543134       RE_GLOBAL(0x00543134, f32)           // origin in x
#define g_Unk_54313c       RE_GLOBAL(0x0054313C, f32)           // and in z
#define g_Unk_543854       RE_GLOBAL(0x00543854, u32)
#define g_Unk_54c68c       RE_GLOBAL(0x0054C68C, f32)           // highest
#define g_Unk_54c690       RE_GLOBAL(0x0054C690, f32)           // lowest
#define g_Players          RE_GLOBAL(0x0054C558, Players)
#define g_CraftRecords     RE_ARRAY(0x0054C778, CraftVars)      // 2
#define g_Unk_54ca38       RE_ARRAY(0x0054CA38, u32)            // 2

RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x004A9340, u8, __fastcall, World_HitRoom,
        (u32 room, const HalVec3* pos, const HalVec3* move, void* hit, u32 flags));
RE_FUNC(0x004EF9E0, void, __thiscall, Players_StopRumble, (Players* p, u32 n));

// fmod, as the original's x87 loop does it.
static inline long double FMod(long double x, long double y)
{
    __asm__("1: fprem\n fnstsw %%ax\n sahf\n jp 1b" : "+t"(x) : "u"(y) : "ax", "cc");
    return x;
}

// An angle of degrees + 180, brought back into -180..180 and negated.
static inline long double WrapNeg(long double v)
{
    long double r = FMod(v + 180.0f, 360.0);
    return -(r < 0.0f ? r + 180.0f : r - 180.0f);
}

// The box of the level a little inside the map: a corner, another, and half its size.
// Quirk: the second corner takes the z bound for its x too.
void __fastcall Level_GetBounds(HalVec3* lo, HalVec3* hi, HalVec3* half)
{
    const u16* map = g_Unk_543120;
    long double w = (long double)(s32)map[0], h = (long double)(s32)map[1];
    long double right = (w - g_Unk_543134) * 4.0f / g_Unk_543128 - 10.0f;
    long double left = -(long double)g_Unk_543134 * 4.0f / g_Unk_543128 + 10.0f;
    f32 leftStored = hal_Rounded(left);
    f32 far = hal_Rounded((h - g_Unk_54313c) * 4.0f / g_Unk_543130 - 10.0f);
    f32 near = hal_Rounded(-(long double)g_Unk_54313c * 4.0f / g_Unk_543130 + 10.0f);

    lo->x = (f32)left;
    lo->y = g_Unk_54c68c;
    lo->z = near;
    hi->x = far;
    hi->y = g_Unk_54c690;
    hi->z = far;
    half->x = (f32)((right - leftStored) * 0.5f);
    half->y = (f32)((long double)g_Unk_54c68c * 0.5f);
    half->z = (f32)(((long double)far - near) * 0.5f);
}
RE_HOOK(0x00489060, Level_GetBounds);

// The angles of a rotation matrix, in degrees and negated.
void __fastcall Mtx_GetAngles(const HalMatrix* m, HalVec3* out)
{
    f32 pitch, yaw, roll;
    long double asinY = Math_Asin(m->m[5]);
    pitch = hal_Rounded(asinY);
    if (__builtin_cosl(asinY) == 0.0f) {
        yaw = 0.0f;
        roll = hal_Rounded(Math_Atan2(m->m[1], m->m[0]));
    } else {
        yaw = hal_Rounded(Math_Atan2(-m->m[2], m->m[8]));
        roll = hal_Rounded(Math_Atan2(-m->m[3], m->m[4]));
    }
    out->x = (f32)WrapNeg((long double)57.29578f * pitch);
    out->y = (f32)WrapNeg((long double)57.29578f * yaw);
    out->z = (f32)WrapNeg((long double)57.29578f * roll);
}
RE_HOOK(0x00489250, Mtx_GetAngles);

// Pitch, yaw and roll that take an object to face along its direction, with `second` as the other vector.
void __fastcall Dir_GetAngles(const HalVec3* dirs, HalVec3* out)
{
    const HalVec3* fwd = (const HalVec3*)((const u8*)dirs + 0xc);
    const HalVec3* second = (const HalVec3*)((const u8*)dirs + 0x18);
    HalMatrix m;
    HalVec3 a, b;
    long double yaw = (long double)Math_Atan2(fwd->x, fwd->z) * 57.29578f;
    out->y = (f32)yaw;
    hal_MtxSetRotY(&m, (f32)-yaw);
    hal_MtxTransformPoint(&m, fwd, &a);
    hal_MtxTransformPoint(&m, second, &b);
    a.x = 0.0f;
    long double down = -((long double)Math_Atan2(a.y, a.z) * 57.29578f);
    out->x = (f32)down;
    hal_MtxSetRotX(&m, (f32)-down);
    hal_MtxTransformPoint(&m, &b, &a);
    if (!(a.y >= 0.0f)) {
        out->x = -out->x;
        out->y = -out->y;
        out->z = 180.0f;
    } else {
        out->z = 0.0f;
    }
}
RE_HOOK(0x004893D0, Dir_GetAngles);

// For a frame: how far `v` is along its level up direction, the bank angle from that, and its pitch.
void __fastcall Frame_GetTilt(const ObjFrame* frame, const HalVec3* v, f32* along, f32* bank, f32* pitch)
{
    HalVec3 vertical = { 0.0f, 1.0f, 0.0f };
    HalVec3 side, up;
    hal_VecCross(&side, &vertical, &frame->fwd);
    hal_VecNormalize(&side);
    hal_VecCross(&up, &frame->fwd, &side);
    hal_VecNormalize(&up);
    f32 d = hal_Rounded(hal_VecDot(v, &up));
    *along = d;
    long double r = FMod((long double)Math_Asin(d) * 57.295776f + 180.0f, 360.0);
    long double a = r < 0.0f ? r + 180.0f : r - 180.0f;
    *bank = (f32)a;
    if (!(frame->up.y >= 0.0f))
        *bank = (f32)(*along > 0.0f ? 180.0f - a : -180.0f - a);

    f32 c = 0.0f;
    if (__builtin_fabsf(frame->fwd.y) < (double)0.99f) {
        HalVec3 level = { frame->fwd.x, 0.0f, frame->fwd.z };
        hal_VecNormalize(&level);
        c = hal_Rounded(hal_VecDot(&level, &frame->fwd));
    }
    r = FMod((long double)Math_Acos(c) * 57.29578f + 180.0f, 360.0);
    a = r < 0.0f ? r + 180.0f : r - 180.0f;
    *pitch = (f32)a;
    if (frame->fwd.y > 0.0f)
        *pitch = (f32)(a * -1.0f);
}
RE_HOOK(0x004894E0, Frame_GetTilt);

// The distance of the camera behind the first player's craft.
void __fastcall Players_SetCameraDistance(Players* p)
{
    if (p->craft[0] != NULL) {
        switch (p->craft[0]->type) {
        case 1:
            p->camDistance = 13.0f;
            return;
        case 2:
            p->camDistance = g_LevelHasRooms ? 3.0f : 10.0f;
            return;
        case 3:
            p->camDistance = g_LevelHasRooms ? 2.0f : 9.0f;
            return;
        case 8:
            p->camDistance = 40.0f;
            return;
        }
    }
    if (g_LevelHasRooms)
        p->camDistance = 7.0f;
    else
        p->camDistance = g_StartLevel >= 7 && g_StartLevel <= 8 ? 9.0f : 30.0f;
}
RE_HOOK(0x00489800, Players_SetCameraDistance);

void __fastcall Players_Init(Players* p)
{
    Ctrl_Init();
    for (int n = 0; n < 2; n++) {
        p->craft[n] = NULL;
        p->objId[n] = 0xffff;
        ControlParams_InitForCraft(&p->control[n], 0);
        g_Unk_54ca38[n] = 0;
        for (int i = 0; i < 12; i++)
            p->unk_140[n][i] = 1.0f;
        p->unk_13c = 0;
        p->unk_1a0[n] = 0;
        p->unk_1b8[n] = 10;
    }
    Players_SetCameraDistance(p);
    p->unk_138 = 99999.0f;
    p->unk_1c = 0.1f;
    p->unk_20 = 0.1f;
    p->unk_134 = -255.0f;
}
RE_HOOK(0x004896F0, Players_Init);

void __fastcall Craft_Clear_48DE60(u8* vars);

void __cdecl Players_InitGlobal(void)
{
    for (int n = 0; n < 2; n++)
        ControlParams_InitForCraft(&g_Players.control[n], 0);
    Players_Init(&g_Players);
}
RE_HOOK(0x004891C0, Players_InitGlobal);

// Restores some of a weapon's charge (craft flag 0x40).
void __thiscall Players_Recharge(Players* p, u32 n, f32 amount)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    u8* v = *(u8* P32*)((u8*)c + 0x6c);
    if (!(c->unk_120 & 0x40) || (c->unk_120 & 0x100000) || (c->unk_120 & 0x80000))
        return;
    f32* charge = (f32*)(v + 0x34);
    if (*charge == c->unk_EC)
        return;
    long double sum = (long double)amount * c->unk_F0 + *charge;
    *charge = (f32)sum;
    if (sum > c->unk_EC)
        *charge = c->unk_EC;
}
RE_HOOK(0x004898E0, Players_Recharge);

// One more unit of the second weapon every 30 (craft flag 0x80), up to the craft's maximum.
void __thiscall Players_Reload(Players* p, u32 n, f32 dt)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    u8* v = *(u8* P32*)((u8*)c + 0x6c);
    if (!(c->unk_120 & 0x80) || (c->unk_120 & 0x100000) || (c->unk_120 & 0x80000))
        return;
    s32* count = (s32*)(v + 0x150);
    f32* timer = (f32*)(v + 0x154);
    if (*count < (s32)c->unk_E8) {
        long double t = (long double)*timer - dt;
        *timer = (f32)t;
        if (t > 0.0f)
            return;
        ++*count;
    }
    *timer = 30.0f;
}
RE_HOOK(0x004899A0, Players_Reload);

// Applies the cheats to a craft as it appears.
void __thiscall Players_ApplyCheats(Players* p, s32 n)
{
    CraftVars* c = p->craft[n];
    p->control[0].unk_6c = 1;
    if (g_Unk_543074 & 0x2)
        c->unk_120 |= 0x20;
    else
        c->unk_120 &= ~0x20u;
    if (g_Unk_543074 & 0x4)
        c->unk_120 |= 0x10;
    else
        c->unk_120 &= ~0x10u;
    if (c->unk_120 & 0x8)
        c->unk_120 |= 0x10;
    if (g_Unk_543074 & 0x20)
        g_Unk_543854 &= ~0x100u;
    else
        g_Unk_543854 |= 0x100;
}
RE_HOOK(0x0048A4C0, Players_ApplyCheats);

void __thiscall Players_Remove(Players* p, s32 n)
{
    if (p->craft[n] == NULL)
        return;
    Players_StopRumble(p, n);
    Obj_Delete(p->objId[n]);
    __builtin_memset(&g_CraftRecords[n], 0, sizeof(CraftVars));
    p->craft[n] = NULL;
    p->objId[n] = 0xffff;
}
RE_HOOK(0x0048ACD0, Players_Remove);

// The height of the ground or floor under pos, and in hit (if given) the contact with its normal turned upwards. In
// rooms: the first thing met going down from 1000 above, else from 1000 below the point.
x87_ret __fastcall Ground_Height(const HalVec3* pos, u32 room, WorldHit* out)
{
    f32 x = pos->x, z = pos->z;
    if (g_HasGround) {
        HalVec3 lo, hi, half;
        Level_GetBounds(&lo, &hi, &half);
        if (!(x >= lo.x) || !(z >= lo.z) || x > hi.x || z > hi.z) {
            if (out) {
                out->normal.x = 0.0f;
                out->normal.y = 1.0f;
                out->normal.z = 0.0f;
                out->pos.x = pos->x;
                out->pos.y = 0.0f;
                out->pos.z = pos->z;
                out->unk_00 = 1;
            }
            return 0.0f;
        }
    }
    if (g_LevelHasRooms) {
        WorldHit hit;
        HalVec3 move = { 0.0f, 1000.0f, 0.0f };
        u8 found = World_HitRoom(room, pos, &move, &hit, 0x23f);
        if (!found) {
            move.y = -1.0f;
            found = World_HitRoom(room, pos, &move, &hit, 0x23f);
        }
        if (!found) {
            // From just below, upwards, starting in the room the last query ended in.
            HalVec3 from = *pos;
            from.x = hal_Rounded((long double)from.x + move.x);
            from.y = hal_Rounded((long double)from.y + move.y);
            from.z = hal_Rounded((long double)from.z + move.z);
            move.y = 1000.0f;
            found = World_HitRoom(*(const u32*)&hit.unk_24[8], &from, &move, &hit, 0x23f);
        }
        if (found) {
            if (out) {
                __builtin_memcpy(out, &hit, 0x34);
                out->normal.x = -out->normal.x;
                out->normal.y = -out->normal.y;
                out->normal.z = -out->normal.z;
            }
            return hit.pos.y;
        }
        if (out) {
            out->normal.x = 0.0f;
            out->normal.y = 1.0f;
            out->normal.z = 0.0f;
        }
        if (g_StartLevel == 0x12)
            return g_Unk_54c690;
        return -690000.0f;
    }
    if (!g_HasGround) {
        if (out) {
            out->normal.x = 0.0f;
            out->normal.y = 1.0f;
            out->normal.z = 0.0f;
        }
        return g_Unk_54c690;
    }
    return Terrain_Height2(out, pos->x, pos->z);
}
RE_HOOK(0x00488D00, Ground_Height);

// A third of the diagonal of the player's vector at +0x16c.
x87_ret __fastcall Players_GetExtent(u32 n)
{
    // Quirk: a player number above 1 reads through a null pointer.
    const u8* config = n < 2 ? g_PlayerCraft[n] : NULL;
    const f32* v = (const f32*)(*(u8* P32 const*)(config + 0x6c) + 0x16c);
    long double x = v[0], y = v[1], z = v[2];
    return __builtin_sqrtl((x * x + z * z) + y * y) / 1.7320508f;
}
RE_HOOK(0x00488FF0, Players_GetExtent);

void __thiscall Players_SetCamDistanceBits(Players* p, u32 bits)
{
    __builtin_memcpy(&p->camDistance, &bits, 4);
}
RE_HOOK(0x004897E0, Players_SetCamDistanceBits);

void __fastcall Vec_Add(HalVec3* v, const HalVec3* add)
{
    v->x += add->x;
    v->y = add->y + v->y;
    v->z = add->z + v->z;
}
RE_HOOK(0x0048A3F0, Vec_Add);

// The C++ static initialisers of the players object and the two craft records, run by the C runtime.
RE_FUNC(0x005056EF, s32, __cdecl, crt_atexit, (void (__cdecl* fn)(void)));

void __cdecl Players_Exit(void)
{
#ifdef RE_FIXES     // closed in a level: the memory manager has ended, and the craft's memory with it
    if (!gsys_IsMemoryInitialized())
        return;
#endif
    for (u32 n = 0; n < 2; n++)
        Players_Remove(&g_Players, n);
}
RE_HOOK(0x00489220, Players_Exit);

void __cdecl Players_RegisterExit(void)
{
    crt_atexit((void (__cdecl*)(void))RE_CODE(0x00489220));
}
RE_HOOK(0x00489200, Players_RegisterExit);

void __cdecl Players_StaticInit(void)
{
    Players_InitGlobal();
    Players_RegisterExit();
}
RE_HOOK(0x004891A0, Players_StaticInit);

void __cdecl CraftRecords_Construct(void)
{
    for (s32 i = 0; i < 2; i++)
        Craft_Clear_48DE60((u8*)&g_CraftRecords[i]);
}
RE_HOOK(0x0048A440, CraftRecords_Construct);

// The destructor of a record is empty.
void __cdecl CraftRecords_Destruct(void)
{
}
RE_HOOK(0x0048A490, CraftRecords_Destruct);

void __cdecl CraftRecords_RegisterExit(void)
{
    crt_atexit((void (__cdecl*)(void))RE_CODE(0x0048A490));
}
RE_HOOK(0x0048A470, CraftRecords_RegisterExit);

void __cdecl CraftRecords_StaticInit(void)
{
    CraftRecords_Construct();
    CraftRecords_RegisterExit();
}
RE_HOOK(0x0048A420, CraftRecords_StaticInit);
