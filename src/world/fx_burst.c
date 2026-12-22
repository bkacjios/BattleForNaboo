// The explosion of something large: fire balls, smoke and pieces thrown out, by one of a few kinds.
#include "re/hook.h"
#include "camera/camera_update.h"
#include "main/random.h"
#include "main/sfx.h"
#include "weapons/explosions.h"

#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)

// Is any part of the vector larger than what counts as nothing?
static inline u8 IsFar(const HalVec3* d)
{
    return !(__builtin_fabsl(d->x) < (double)1e-05f) || !(__builtin_fabsl(d->y) < (double)1e-05f) ||
           !(__builtin_fabsl(d->z) < (double)1e-05f);
}

static inline u32 RandomCount(void)
{
    return ((s16)Random_Next() & 3) + 2;
}

// A line of explosions going down, with a second kind of cloud under the later half.
static void Column(const HalVec3* pos, f32 size)
{
    const s32 r = (s16)(Random_Next() & 3);
    const u32 count = (u32)(s32)((x87)r + size + 1.0f);
    const x87 fx = (x87)size * (1.0f / 6.0f);
    const f32 f = hal_Rounded(fx);
    x87 kx = 1.0f;
    if (fx > 1.0f)
        kx = f > 3.0f ? 3.0f : f;
    const f32 k = hal_Rounded(kx * 0.1f);
    HalVec3 at;
    f32 y = hal_Rounded((x87)size + pos->y);
    f32 wait = 0.0f;
    const x87 n = (x87)count;
    const f32 waitStep = hal_Rounded((x87)0.5f / n);
    const f32 drop = hal_Rounded((x87)size / n);
    if (!count)
        return;
    const u32 half = count >> 1;
    for (u32 i = 0; i < count; i++) {
        const s32 v = (s16)(Random_Next() & 0xff);
        at.x = pos->x;
        at.z = pos->z;
        const f32 s = hal_Rounded(((x87)v * (1.0f / 256.0f) + 1.0f) * k * 0.3f);
        y = hal_Rounded((x87)y - drop);
        at.y = y;
        if (!(i & 1))
            Explosion_Spawn(&at, i == 0, s, RE_AT(&wait, u32), 0xffffffff);
        if (i >= half && !(i & 1)) {
            HalVec3 low;
            low.x = at.x;
            low.y = hal_Rounded((x87)at.y - (x87)drop * 4.0f);
            low.z = at.z;
            const u8 color[4] = { 0, 0, 0, 0xff };
            const f32 later = hal_Rounded((x87)wait + 1.0f);
            const f32 small = hal_Rounded((x87)s * 0.3f);
            Explosion_SpawnOther(&low, (u32)color, RE_AT(&small, u32), RE_AT(&later, u32));
        }
        wait = hal_Rounded((x87)wait + waitStep);
    }
}

// Pieces thrown from around pos, more when close to the camera.
static void Pieces(const HalVec3* pos, f32 size, u16 room, u8 near, u8 big)
{
    f32 closeness = 1.0f;
    const Camera* cam = Camera_Get(0);
    if (cam && !near) {
        const HalVec3 p = *pos;
        const HalVec3* eye = &Camera_Get(0)->body.frame.pos;
        HalVec3 d;
        d.x = hal_Rounded((x87)p.x - eye->x);
        d.y = hal_Rounded((x87)p.y - eye->y);
        d.z = hal_Rounded((x87)p.z - eye->z);
        if (IsFar(&d)) {
            const x87 len = __builtin_sqrtl((x87)d.z * d.z + (x87)d.y * d.y + (x87)d.x * d.x);
            const x87 c = (x87)1.0f - len * 0.0025f;
            closeness = hal_Rounded(c);
            if (!(c > 0.0f))
                return;
            const HalVec3* fwd = &Camera_Get(0)->body.frame.fwd;
            if ((x87)d.z * fwd->z + (x87)d.y * fwd->y + (x87)d.x * fwd->x > 0.0f)
                return;
        }
    }
    const f32 half = hal_Rounded((x87)size * 0.5f);
    const u32 extra = (u16)Random_Next() & 3;
    u32 count = extra + (u32)(s32)((x87)(big ? 4 : 2) + half);
    count = (u32)(s64)((x87)count * closeness);
    const u32 most = big ? 12 : 8;
    if (count > most)
        count = most;
    if (!count)
        return;
    const f32 speed = (f32)(s32)half;
    do {
        HalVec3 at, dir;
        Sfx_RandomDownDir(&at, &dir, speed, 0x2d, 0, 0);
        at.x = hal_Rounded((x87)at.x + pos->x);
        at.y = hal_Rounded((x87)at.y + pos->y);
        at.z = hal_Rounded((x87)at.z + pos->z);
        Sfx_RandomScale(&dir, 8.0f, 12.0f);
        const f32 life = hal_Rounded(__builtin_fabsl(((x87)Random_Float() - 0.5f) * 0.4f) + (double)0.7f);
        const f32 width = hal_Rounded(__builtin_fabsl(((x87)Random_Float() - 0.5f) * 0.6f) + 0.5);
        const f32 rate = hal_Rounded(__builtin_fabsl(((x87)Random_Float() - 0.5f) * 10.0f) + 15.0);
        Sfx_SpawnDebris(&at, &dir, rate, width, life, room);
    } while (--count);
}

// type: 0 small, 1 to 3 kinds, others the default. near: pieces also from far away; big: more of them.
void __fastcall Fx_Explode(const HalVec3* pos, u8 type, f32 size, u32 room, u8 near, u8 big)
{
    if (type == 3) {
        Column(pos, size);
        return;
    }
    const f32 spread = hal_Rounded((x87)size * 0.5f);
    if (!(size > 1.0f) || type == 0) {
        Explosion_SpawnSeries(pos, RandomCount(), spread, 0.1f, 0.1f, 0.1f, 0xffffffff);
        return;
    }
    if (type == 1) {
        Sfx_SpawnFlashDefault(pos, NULL, NULL, hal_Rounded((x87)size * 1.25), 1.0f);
        Explosion_SpawnSeries(pos, 10, spread, 0.1f, 0.05f, 0.1f, 0xffffffff);
    } else if (type == 2) {
        Sfx_SpawnExplosionFlash(2, pos, NULL, NULL, 0.0f, size, 1.0f, 1.0f);
        Sfx_SpawnExplosionFlash(1, pos, NULL, NULL, 0.0f, hal_Rounded((x87)size * 1.25f), 1.0f, 1.0f);
    } else {
        const f32 range = g_LevelHasRooms ? 0.05f : 0.1f;
        Explosion_SpawnSeries(pos, RandomCount(), spread, range, range, 0.1f, 0xffffffff);
    }
    Pieces(pos, size, (u16)room, near, big);
}
RE_HOOK(0x004A2CF0, Fx_Explode);
