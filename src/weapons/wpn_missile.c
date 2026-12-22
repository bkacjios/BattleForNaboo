// Missiles. The handler, the steering and the splitting are still the original ones.
#include "re/hook.h"
#include "musyx/lib.h"
#include "weapons/weapons.h"

// The part of the missile object's variables used here.
typedef struct MissileSoundVars {
    u32 unk_00;
    HalVec3 pos;                /* +0x04 */
    u8 unk_10[0x18];
    HalVec3 dir;                /* +0x28 */
    u8 unk_34[0x44];
    f32 beepTimer;              /* +0x78 */
    u8 unk_7c[5];
    u8 emitterOn;               /* +0x81 */
    u16 unk_82;
    u8 emitter[1];              /* +0x84 SND_EMITTER */
} MissileSoundVars;

RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (const HalVec3* pos, u32 sound));
RE_FUNC(0x00455A60, void, __fastcall, Sfx_AddEmitter, (void* emitter, const HalVec3* pos, const HalVec3* dir, u32 sound));
RE_FUNC(0x004438C0, s32, __fastcall, Ai_FindBestTarget, (void* query));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));

// The warning of an approaching missile: beeps faster the nearer it is, and a steady tone within 6 units.
void __thiscall Missile_UpdateWarning(MissileSoundVars* m, f32 dist, f32 dt)
{
    long double left = (long double)m->beepTimer - dt;
    m->beepTimer = (f32)left;
    if (dist > 6.0f) {
        if (left > 0.0f)
            return;
        if (m->emitterOn == 1) {
            m->emitterOn = 0;
            sndRemoveEmitter((SND_EMITTER*)m->emitter);
        }
        m->beepTimer = (f32)((long double)dist * 0.04f);
        Sfx_PlayAt(&m->pos, 0x40);
    } else {
        m->beepTimer = 0.0f;
        if (m->emitterOn == 0) {
            m->emitterOn = 1;
            Sfx_AddEmitter(m->emitter, &m->pos, &m->dir, 0xd);
        }
    }
}
RE_HOOK(0x0049F940, Missile_UpdateWarning);

typedef struct TargetQuery {
    HalVec3 pos, fwd;
    u32 unk_18;
    u32 unk_1c;
    u32 unk_20;                 /* 0 */
    const u8* lists;
    u32 unk_28;                 /* 0xffff */
    u8 unk_2c;                  /* 1 */
    u8 unk_2d[3];
    u32 found[32];
} TargetQuery;

// Fills out with `count` targets, going round those found if there are fewer. Returns their number (count if it
// filled up). Quirk: with none found, out gets whatever was on the stack.
s32 __fastcall Missile_PickTarget(const ObjBody* from, s32 count, u32 queryA, u32 queryB, u32* out)
{
    u8 lists[4] = { 1, 2, 3, 0xff };
    TargetQuery q;
    q.pos = from->frame.pos;
    q.fwd = from->frame.fwd;
    q.unk_18 = queryB;
    q.unk_1c = queryA;
    q.unk_20 = 0;
    q.lists = lists;
    q.unk_28 = 0xffff;
    q.unk_2c = 1;
    s32 n = Ai_FindBestTarget(&q);
    if (n > 0 && n < count) {
        for (s32 i = 0; i < count - n; i++)
            q.found[n + i] = q.found[i];
        n = count;
    }
    hal_MemCopy(out, q.found, count * 4);
    return n;
}
RE_HOOK(0x0049FC80, Missile_PickTarget);
