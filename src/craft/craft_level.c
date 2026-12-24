// Turning a craft back upright, or along the normal of the ground under it.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/frame.h"
#include "craft/players.h"
#include "craft/craft_local.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_Analog         RE_ARRAY(0x0055D888, f32)     // [9]
#define g_LevelAngle     RE_GLOBAL(0x0051B198, f32)    // a constant

void __thiscall Players_Level(Players* p, u32 n, f32 dt);

static inline u8 Vec_IsZero(const HalVec3* a)
{
    return !(a->x < 0.0f || a->x > 0.0f) && !(a->y < 0.0f || a->y > 0.0f) && !(a->z < 0.0f || a->z > 0.0f);
}

static inline u8 Is_Zero(f32 x)
{
    return !(x < 0.0f || x > 0.0f);
}

// For the craft of type 1 while it is rolled: the normal, leaned towards the vertical by how far the craft is rolled
// from it across the surface.
static HalVec3 Level_Leaned(const CraftObj* v, const HalVec3 up)
{
    HalVec3 side = v->right;
    side.y = 0.0f;
    long double inv = 1.0f / __builtin_sqrtl((long double)side.z * side.z + (long double)side.x * side.x);
    side.x = hal_Rounded((long double)side.x * inv);
    long double z = inv * side.z;
    const HalVec3* ground = &v->floorNormal;
    long double d = z * ground->z + (long double)side.y * ground->y + (long double)side.x * ground->x;
    if (!(__builtin_fabsl(d) > 0.009999999776482582))
        return up;

    long double back = -d;
    HalVec3 flat = *ground;
    flat.x = hal_Rounded((long double)flat.x * back);
    flat.y = hal_Rounded((long double)flat.y * back);
    long double flatZ = back * flat.z;
    flat.x = hal_Rounded((long double)flat.x + side.x);
    flat.y = hal_Rounded((long double)flat.y + side.y);
    flatZ += z;
    f32 dot = hal_Rounded(flatZ * z + (long double)flat.x * side.x + (long double)flat.y * side.y);
    long double a = __builtin_fabsl((long double)Math_Acos(dot) * 57.29578f) * 0.022222222222222223;
    if (a > 1.0f)
        a = 1.0f;

    f32 riseY = hal_Rounded(1.0f - (long double)up.y);
    f32 riseZ = -up.z;
    f32 x = hal_Rounded(-(long double)up.x * a);
    riseY = hal_Rounded((long double)riseY * a);
    long double addZ = a * riseZ;
    HalVec3 out;
    out.x = hal_Rounded((long double)x + up.x);
    out.y = hal_Rounded((long double)riseY + up.y);
    out.z = hal_Rounded(addZ + up.z);
    if (Vec_IsZero(&out))
        return up;
    hal_VecNormalize(&out);
    return out;
}

void __thiscall Players_Level(Players* p, u32 n, f32 dt)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    if ((c->statusFlags & CRAFTST_OUT_OF_BOUNDS) || v->levelTime > 0.0f)
        return;

    u8 level = 0;
    HalVec3 up = v->floorNormal;             // the normal of the ground
    f32 height = hal_Rounded((long double)v->floor - v->body.frame.pos.y);
    if (!(c->statusFlags & CRAFTST_GROUND) && height > c->nearGroundHeight)
        up = (HalVec3){ 0.0f, 1.0f, 0.0f };
    v->floorNormal = up;

    u32 flags = c->statusFlags;
    u8 upright = (flags & CRAFTST_RIGHTING) != 0;
    u8 keep = 0;
    if ((flags & CRAFTST_AUTO_PITCH) && !(flags & CRAFTST_TOUCHING)) {
        if (flags & CRAFTST_GROUND) {
            if (Is_Zero(g_Analog[0]))
                upright = 1, keep = 1;
        } else if (Is_Zero(g_Analog[0]) && Is_Zero(g_Analog[1])) {
            if (!(v->body.frame.fwd.y >= 0.0f) && !(c->pitchDeadAngle > __builtin_fabsl((long double)v->angles.x)))
                upright = 1, keep = 1;
            else if (!(__builtin_fabsl((long double)v->angles.x) < 0.5))
                keep = upright;
        }
    }
    if (keep)
        c->statusFlags = flags | CRAFTST_RIGHTING;
    else {
        upright = 0;
        c->statusFlags = flags & ~(u32)CRAFTST_RIGHTING;
    }

    HalVec3 target, dir;
    u8 lean = Is_Zero(g_Analog[1]) && (c->statusFlags & CRAFTST_AUTO_ROLL);
    if (lean) {
        if (((c->statusFlags & CRAFTST_GROUND) && !(c->statusFlags & CRAFTST_FREE_PITCH)) || !(height > c->nearGroundHeight)) {
            f32 limit = g_LevelAngle;
            long double angle =
                __builtin_fabsl((long double)Math_Acos((f32)hal_VecDot(&v->body.frame.up, &up)));
            lean = !(limit >= angle);
        } else {
            lean = (Is_Zero(g_Analog[0]) || v->body.frame.up.y > 0.5f) &&
                   !(c->rollDeadAngle > __builtin_fabsl((long double)v->angles.z));
        }
    }
    if (lean)
        level = 1;
    else if (!upright)
        return;

    u8 overGround = !(((c->statusFlags & CRAFTST_GROUND) && !(c->statusFlags & CRAFTST_FREE_PITCH)) || !(height > c->nearGroundHeight));
    if (lean && !upright) {
        // Keeps the nose and takes the part of the normal that is at right angles to it.
        target = overGround ? (HalVec3){ 0.0f, 1.0f, 0.0f } : up;
        HalVec3 side;
        hal_VecCross(&side, &target, &v->body.frame.fwd);
        hal_VecCross(&target, &v->body.frame.fwd, &side);
        dir = v->body.frame.fwd;
    } else {
        if (!overGround) {
            target = up;
            if (c->craftType == CRAFT_STAP && !(__builtin_fabsl((long double)v->right.y) >= 0.949999988079071))
                target = Level_Leaned(v, up);
            HalVec3 side;
            hal_VecCross(&side, &target, &v->body.frame.fwd);
            hal_VecCross(&dir, &side, &target);
        } else {
            target = (HalVec3){ 0.0f, 1.0f, 0.0f };
            if (!(__builtin_fabsl((long double)v->body.frame.fwd.y) >= 0.9))
                dir = (HalVec3){ v->body.frame.fwd.x, 0.0f, v->body.frame.fwd.z };
            else
                dir = (HalVec3){ v->body.frame.up.x, 0.0f, v->body.frame.up.z };
        }
        if (!level) {
            // Keeps the wing level and takes the normal from that.
            hal_VecNormalize(&dir);
            const HalVec3* right = &v->right;
            target.x = hal_Rounded((long double)dir.y * right->z - (long double)dir.z * right->y);
            target.y = hal_Rounded((long double)dir.z * right->x - (long double)dir.x * right->z);
            target.z = hal_Rounded((long double)dir.x * right->y - (long double)dir.y * right->x);
            hal_VecNormalize(&target);
        }
    }
    hal_VecNormalize(&dir);

    ObjFrame frame;
    __builtin_memset(&frame, 0, sizeof frame);     // Quirk: the position is left uninitialised
    frame.fwd = dir;
    frame.up = target;
    HalMatrix m;
    HalQuat goal, turned;
    Frame_ToMatrix(&m, &frame, 1.0f);
    hal_QuatFromMtx(&m, &goal);
    const f32* g = (const f32*)&goal;
    f32* q = &v->quat.w;
    f32 dot = hal_Rounded((long double)g[1] * q[1] + (long double)g[0] * q[0] + (long double)g[3] * q[3] +
                    (long double)g[2] * q[2]);
    long double between = (long double)Math_Acos(dot) * 57.29578f;
    f32 angle = hal_Rounded(between);
    long double rate = g_LevelHasRooms ? 4.0f : (c->statusFlags & CRAFTST_GROUND) ? 6.0f : 2.0f;
    rate *= dt;
    if (rate > 1.0f)
        rate = 1.0f;
    long double step = between * rate;
    f32 t = 1.0f;
    if (__builtin_fabsl(step) > 9.999999747378752e-05)
        t = hal_Rounded(step / angle);
    hal_QuatSlerp((const HalQuat*)q, &goal, t, &turned);
    *(HalQuat*)q = turned;
    Craft_ApplyQuat(v, &m,
                    (long double)q[2] * q[2] + (long double)q[3] * q[3] + (long double)q[0] * q[0] +
                        (long double)q[1] * q[1]);
}
RE_HOOK(0x004921C0, Players_Level);
