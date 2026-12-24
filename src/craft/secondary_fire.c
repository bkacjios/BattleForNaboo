// The secondary weapons in the air: firing, the lock on a target and the arc of a lobbed shot.
#include "re/hook.h"
#include "main/controller.h"
#include "main/model.h"
#include "musyx/lib.h"
#include "weapons/weapons.h"
#include "world/ground.h"
#include "craft/players.h"
#include "craft/secondary.h"

#define g_TargetLists     RE_ARRAY(0x00532C88, u16)           // object lists that can be locked, ended by 0xffff
#define g_Options         RE_GLOBAL(0x00543074, u32)
#define g_ObjLists        RE_ARRAY(0x005430A8, ObjId)
#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)
#define g_HasGround       RE_GLOBAL(0x0054310C, u8)
RE_VAR(0x00543120, GroundMap*, g_Map);
#define g_GridScaleX      RE_GLOBAL(0x00543128, f32)
#define g_GridScaleZ      RE_GLOBAL(0x00543130, f32)
#define g_GridOriginX     RE_GLOBAL(0x00543134, f32)
#define g_GridOriginZ     RE_GLOBAL(0x0054313C, f32)

// Values by type and upgrade: [type][upgraded].
#define g_LevelPower      RE_ARRAY(0x0052B640, f32)           // [level] damage scale
#define g_ShotSize        ((const HalVec3*)RE_ADDR(0x00532C90))
#define g_ShotSizeSmall   ((const HalVec3*)RE_ADDR(0x0051C290))
#define g_ShotSizeSmall2  ((const HalVec3*)RE_ADDR(0x0051C2A0))
#define g_Value2(a)       ((f32*)(a))                          // [2]
#define g_Turn2(a)        ((u32*)(a))                          // [2]

RE_FUNC(0x0043B070, const u8*, __fastcall, Room_GetVisible, (u32 room));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, void* hit, u32 flags));
RE_FUNC(0x00453D40, void, __fastcall, Camera_Unk_453D40, (u32 view, u32 player));
RE_FUNC(0x00453DD0, void, __fastcall, Camera_Unk_453DD0, (u32 view));
RE_FUNC(0x004559B0, void, __fastcall, Sound_PlayLoopSound, (u8 volume, u32 index));
RE_FUNC(0x00455A60, void, __fastcall, Sfx_AddEmitter, (void* emitter, const HalVec3* pos, const HalVec3* dir, u32 sound));
RE_FUNC(0x00455B40, void, __fastcall, Sfx_MoveEmitter, (void* emitter, const HalVec3* pos, const HalVec3* dir, u32 sound));
RE_FUNC(0x00455990, void, __fastcall, Sound_PlayAt, (const void* at, u32 index));
RE_FUNC(0x004F5560, u32, __fastcall, sndFXPitchBend, (u32 voice, u16 pitch));

// The target ahead: the nearest object of the lockable lists within a narrow cone. A better one has to stay better for
// two seconds before the current target is given up.
u32 __fastcall Secondary_FindTarget(const ObjBody* body, u32 current, HalVec3* out, Secondary* s, u8* listOut, f32 dt)
{
    const u8* visible = NULL;
    if (g_LevelHasRooms) {
        u16 room = g_GameConfig->obj->inst->room;
        if (room == 0xFFFF)
            return 0xFFFF;
        visible = Room_GetVisible(room);
    }
    u32 best = 0xFFFF;
    u8 currentSeen = 0, currentList = 0, bestList = 0;
    HalVec3 currentPos, bestPos;
    f32 bestDist = 0.0f;
    u32 list = 0;
    for (const u16* l = g_TargetLists; *l != 0xFFFF; l++, list++) {
        u32 next;
        for (u32 id = List_First(g_ObjLists[*l], &next); id != 0xFFFF; id = List_Next(&next)) {
            GameObj* obj = Obj_Get(id);
            if (obj->flags & 0x800)
                continue;
            ModelInst* inst = obj->inst;
            if (g_LevelHasRooms) {
                u16 room = inst->room;
                if (room != 0xFFFF && !(visible[room >> 3] & (1 << (room & 7))))
                    continue;
            }
            HalVec3 pos;
            if (inst != NULL)
                pos = *(const HalVec3*)Model_GetBoundingSphere(inst);
            else
                pos = obj->frame->pos;
            HalVec3 delta;
            delta.x = pos.x - body->frame.pos.x;
            delta.y = pos.y - body->frame.pos.y;
            delta.z = pos.z - body->frame.pos.z;
            f32 dist = hal_Rounded(hal_VecLength(&delta));
            if (!(dist > 0.0f) || !(dist < 600.0f))
                continue;
            delta.x = delta.x / dist;
            delta.y = delta.y / dist;
            delta.z = delta.z / dist;
            if (!(hal_VecDot(&delta, &body->frame.fwd) > 0.985f))
                continue;
            if (id == current) {
                currentSeen = 1;
                currentPos = pos;
                currentList = (u8)list;
            }
            if (best != 0xFFFF && bestDist < dist)
                continue;
            if (g_HasGround) {
                HalVec3 move;
                move.x = pos.x - body->frame.pos.x;
                move.y = pos.y - body->frame.pos.y;
                move.z = pos.z - body->frame.pos.z;
                CollideHit hit;
                if (Ground_HitSegment(&body->frame.pos, &move, &hit, 0xFF))
                    continue;
            }
            best = id;
            bestDist = dist;
            bestPos = pos;
            bestList = (u8)list;
        }
    }
    if (currentSeen && best != current) {
        long double t = (long double)dt + s->seeTimer;
        s->seeTimer = (f32)t;
        if (t < 2.0f) {
            *out = currentPos;
            *listOut = currentList;
            return current;
        }
    }
    s->seeTimer = 0.0f;
    if (best != 0xFFFF) {
        *out = bestPos;
        *listOut = bestList;
    }
    return best;
}
RE_HOOK(0x004E2320, Secondary_FindTarget);

// Follows the path of a shot lobbed with `speed` for up to five seconds; 1 with the point where it hits the ground.
static u8 TraceArc(HalVec3* out, const ObjBody* body, const HalVec3* start, f32 speed, u8 lift)
{
    HalVec3 cur = *start;
    f32 t = 0.0f;
    long double vx = (long double)body->frame.fwd.x * speed + body->vel.x;
    long double y = (long double)body->frame.fwd.y * speed + body->vel.y;
    if (lift)
        y += 2.0f;
    f32 vy = hal_Rounded(y);
    f32 vz = hal_Rounded((long double)body->frame.fwd.z * speed + body->vel.z);
    f32 dx = hal_Rounded(vx * 0.1f);
    f32 dz = hal_Rounded((long double)vz * 0.1f);
    for (;;) {
        HalVec3 next, move;
        next.x = hal_Rounded((long double)dx + cur.x);
        next.y = hal_Rounded((long double)vy * 0.1f + cur.y);
        next.z = hal_Rounded((long double)dz + cur.z);
        vy = hal_Rounded((long double)vy + 9.6f);
        move.x = next.x - cur.x;
        move.y = next.y - cur.y;
        move.z = next.z - cur.z;
        u8 inside = 1;
        if (g_HasGround) {
            u16 width = g_Map->rows;
            f32 max = hal_Rounded(((long double)width - g_GridOriginZ) * 4.0f / g_GridScaleZ - 10.0f);
            long double minX = -(long double)g_GridOriginX * 4.0f / g_GridScaleX + 10.0f;
            f32 minZ = hal_Rounded(-(long double)g_GridOriginZ * 4.0f / g_GridScaleZ + 10.0f);
            // Quirk: the upper limit of x is used for z too.
            inside = !(cur.x < minX) && !(cur.z < minZ) && !(cur.x > max) && !(cur.z > max);
        }
        if (inside) {
            CollideHit hit;
            if (Ground_HitSegment(&cur, &move, &hit, 0xFF)) {
                *out = hit.pos;
                return 1;
            }
        }
        long double later = (long double)t + 0.1f;
        cur = next;
        t = hal_Rounded(later);
        if (!(later < 5.0f))
            return 0;
    }
}

u8 __fastcall Secondary_ArcShort(HalVec3* hit, const ObjBody* body, const HalVec3* start)
{
    return TraceArc(hit, body, start, 50.0f, 1);
}
RE_HOOK(0x004E2750, Secondary_ArcShort);

u8 __fastcall Secondary_ArcLong(HalVec3* hit, const ObjBody* body, const HalVec3* start)
{
    return TraceArc(hit, body, start, 200.0f, 0);
}
RE_HOOK(0x004E29F0, Secondary_ArcLong);

static void Lob(Secondary* s, const ObjBody* body, u8 type)
{
    if (type == SECONDARY_LOBBED_BOMB)
        s->aimFound = Secondary_ArcLong(&s->aim, body, &body->frame.pos);
    else
        s->aimFound = Secondary_ArcShort(&s->aim, body, &body->frame.pos);
}

static void Wait(Secondary* s)
{
    s->state = SECST_CLOSING;
    s->timer = 0.5f;
}

static void Restart(Secondary* s)
{
    s->state = SECST_OPENING;
    s->timer = 0.5f;
}

// One frame of a unit's weapon. `fire` is the button, which fires on release, or on the press with the other setting.
// Returns 1 when a shot leaves; targetOut gets the locked object of types 3 and 8.
u8 __fastcall Secondary_Update(u8 unit, ObjBody* body, f32 dt, u8 fire, u32* targetOut)
{
    Secondary* s = &g_Secondaries[unit];
    u8 fired = 0;
    s->showSights = (g_Options >> 4) & 1;
    if ((g_GameConfig->statusFlags & CRAFTST_IN_HANGAR) == CRAFTST_IN_HANGAR)
        s->showSights = 0;
    s->ammoShown = (u8)g_GameConfig->obj->ammo;
    u8 blocked = Ctrl_IsActionPressed(0, ACT_FIRE) != 0 || s->ammoShown == 0;
    if (s->type == SECONDARY_BOMB) {
        if (Secondary_IsBusy(0))
            Camera_Unk_453D40(0, g_PlayerObjIds[0]);
        else
            Camera_Unk_453DD0(0);
    }

    u8 type = s->type;
    switch (type) {
    case SECONDARY_CHARGED:     // held and charged
        switch (s->state) {
        case SECST_IDLE:
            if (!fire)
                break;
            if (s->ammoShown != 0) {
                s->state = SECST_OPENING;
                s->charge = 0.0f;
                Sfx_AddEmitter(&s->emitter, &body->frame.pos, &body->vel, 0x1D);
                sndFXPitchBend(sndCheckEmitter(&s->emitter), 0);
                s->emitterOn = 1;
            } else {
                Sound_PlayLoopSound(0x40, 0x6B);
                s->state = SECST_OPEN;
            }
            break;
        case SECST_OPENING: {
            long double charge = (long double)dt + s->charge;
            s->charge = (f32)charge;
            long double level = charge * 0.33333334f + 0.1f;
            f32 pitch = hal_Rounded(level);
            if (level > 1.0f)
                pitch = 1.0f;
            if (!fire) {
                sndRemoveEmitter(&s->emitter);
                s->emitterOn = 0;
                s->state = SECST_IDLE;
                if (s->charge > 0.0f)
                    fired = 1;
            } else if (s->emitterOn) {
                Sfx_MoveEmitter(&s->emitter, &body->frame.pos, &body->vel, 0x1D);
                u16 bend = (u16)(s32)((long double)pitch * 10240.0f);
                sndFXPitchBend(sndCheckEmitter(&s->emitter), bend);
            }
            break;
        }
        case SECST_OPEN:
            if (!fire)
                s->state = SECST_IDLE;
            break;
        }
        break;

    case SECONDARY_MISSILE:     // fired on the press
    case SECONDARY_TORPEDO:
    case SECONDARY_CLUSTER:
    case SECONDARY_HOMING_CLUSTER:
        if (s->state == SECST_IDLE) {
            if (!fire)
                break;
            if (s->ammoShown != 0)
                fired = 1;
            else
                Sound_PlayLoopSound(0x40, 0x6B);
            s->state = SECST_OPENING;
        } else if (s->state == SECST_OPENING) {
            if (!fire)
                s->state = SECST_IDLE;
        }
        break;

    case SECONDARY_HOMING_MISSILE:     // locks on a target
    case SECONDARY_HOMING_TORPEDO:
        switch (s->state) {
        case SECST_IDLE:
            if (fire && s->ammoShown != 0 && !blocked) {
                s->state = SECST_OPENING;
                s->level = 0;
                s->timer = 0.5f;
                s->armed = 0;
                s->heldTime = 0.0f;
            } else if (fire) {
                Sound_PlayLoopSound(0x40, 0x6B);
                s->state = SECST_WAIT_RELEASE;
            }
            break;
        case SECST_OPENING: {
            if (blocked) {
                s->timer = hal_Rounded(0.5f - (long double)s->timer);
                s->state = SECST_CLOSING;
                break;
            }
            f32 held = hal_Rounded((long double)dt + s->heldTime);
            long double t = (long double)s->timer - dt;
            s->heldTime = held;
            s->timer = (f32)t;
            if (t > 0.0f) {
                s->level = (u8)(0xBE - (u8)(s32)(t * 380.0f));
                if (s->fireOnRelease == 0) {
                    if (!fire) {
                        s->armed = 1;
                        break;
                    }
                    if (!s->armed)
                        break;
                    s->armed = 0;
                    if (!(held < 0.42f)) {
                        s->timer = hal_Rounded(0.5f - (long double)s->timer);
                        s->state = SECST_CLOSING;
                        break;
                    }
                    fired = 1;
                    s->tapped = 1;
                } else {
                    if (fire)
                        break;
                    s->armed = 1;
                }
                s->timer = hal_Rounded(0.5f - (long double)s->timer);
                s->state = SECST_CLOSING;
            } else {
                s->level = 0xBE;
                s->state = SECST_OPEN;
                s->target = 0xFFFF;
                s->locked = 0;
                s->lastTarget = 0xFFFF;
            }
            break;
        }
        case SECST_OPEN: {
            if (blocked) {
                s->locked = 0;
                s->target = 0xFFFF;
                Wait(s);
                break;
            }
            HalVec3 aim;
            u8 list;
            u32 found = Secondary_FindTarget(body, s->target, &aim, s, &list, dt);
            if (!s->locked) {
                if (found != 0xFFFF && found == s->target) {
                    long double t = (long double)s->lockTimer - dt;
                    s->lockTimer = (f32)t;
                    if (t < 0.0f) {
                        s->locked = 1;
                        s->lockTimer = 2.5f;
                        s->aim = aim;
                        Sound_PlayLoopSound(0x40, list >= 4 ? 0x6A : 0x68);
                    }
                } else {
                    s->lockTimer = 0.8f;
                    s->target = found;
                }
            } else if (found == s->target) {
                s->lockTimer = 2.5f;
                s->aim = aim;
            } else {
                long double t = (long double)s->lockTimer - dt;
                s->lockTimer = (f32)t;
                if (t < 0.0f) {
                    s->locked = 0;
                    s->target = 0xFFFF;
                } else {
                    GameObj* obj = Obj_Get(s->target);
                    if (obj != NULL) {
                        if (obj->inst != NULL)
                            s->aim = *(const HalVec3*)Model_GetBoundingSphere((ModelInst*)obj->inst);
                        else
                            s->aim = obj->frame->pos;
                    }
                }
            }
            if (s->fireOnRelease == 0) {
                if (!fire) {
                    s->armed = 1;
                    break;
                }
                if (!s->armed)
                    break;
                s->armed = 0;
            } else if (fire) {
                break;
            }
            if (s->locked) {
                fired = 1;
                *targetOut = s->target;
            }
            s->locked = 0;
            s->target = 0xFFFF;
            Wait(s);
            break;
        }
        case SECST_CLOSING: {
            long double t = (long double)s->timer - dt;
            s->timer = (f32)t;
            if (!(t > 0.0f)) {
                s->level = 0;
                s->state = SECST_IDLE;
                break;
            }
            s->level = (u8)(s32)(t * 380.0f);
            if (blocked)
                break;
            if (s->fireOnRelease == 0) {
                if (!fire) {
                    s->armed = 1;
                    break;
                }
                if (!s->armed)
                    break;
                s->armed = 0;
            } else if (!fire) {
                break;
            }
            if (s->ammoShown != 0)
                Restart(s);
            break;
        }
        case SECST_WAIT_RELEASE:
            if (!fire)
                s->state = SECST_IDLE;
            break;
        }
        break;

    case SECONDARY_BOMB:     // lobbed, with the arc shown
    case SECONDARY_LOBBED_BOMB:
        switch (s->state) {
        case SECST_IDLE:
            if (!fire)
                break;
            if (s->ammoShown == 0 || blocked) {
                Sound_PlayLoopSound(0x40, 0x6B);
                s->state = SECST_WAIT_RELEASE;
            } else if (body->frame.up.y > 0.0f) {
                s->state = SECST_OPENING;
                s->level = 0;
                s->timer = 0.5f;
                s->armed = 0;
            }
            break;
        case SECST_OPENING: {
            u8 cancel = blocked;
            if (!cancel) {
                long double t = (long double)s->timer - dt;
                s->timer = (f32)t;
                if (t > 0.0f) {
                    s->level = (u8)(0xC8 - (u8)(s32)(t * 400.0f));
                } else {
                    s->level = 0xC8;
                    s->state = SECST_OPEN;
                }
                Lob(s, body, type);
                if (s->fireOnRelease == 0) {
                    if (!fire) {
                        s->armed = 1;
                    } else if (s->armed) {
                        s->armed = 0;
                        fired = 1;
                        cancel = 1;
                    }
                } else if (!fire) {
                    fired = 1;
                    cancel = 1;
                }
                if (!cancel && !(body->frame.up.y > 0.0f))
                    cancel = 1;
            }
            if (cancel) {
                s->timer = hal_Rounded(0.5f - (long double)s->timer);
                s->state = SECST_CLOSING;
            }
            break;
        }
        case SECST_OPEN: {
            Lob(s, body, type);
            u8 release = blocked;
            if (!release) {
                if (s->fireOnRelease != 0) {
                    if (!fire) {
                        fired = 1;
                        release = 1;
                    }
                } else if (!fire) {
                    s->armed = 1;
                } else if (s->armed) {
                    s->armed = 0;
                    fired = 1;
                    release = 1;
                }
                if (!release && !(body->frame.up.y > 0.0f))
                    release = 1;
            }
            if (!release)
                break;
            // The weapon of level 8 stays up while its craft is barely moving.
            if (g_GameConfig->craftType == CRAFT_AAT &&
                g_GameConfig->obj->rawSpeed < 0.1f && s->ammoShown > 1 && !blocked)
                s->armed = 0;
            else
                Wait(s);
            break;
        }
        case SECST_CLOSING: {
            long double t = (long double)s->timer - dt;
            s->timer = (f32)t;
            if (t > 0.0f) {
                s->level = (u8)(s32)(t * 400.0f);
            } else {
                s->level = 0;
                s->state = fire ? SECST_WAIT_RELEASE : SECST_IDLE;
            }
            Lob(s, body, type);
            if (blocked || s->ammoShown == 0 || !(body->frame.up.y > 0.0f))
                break;
            if (s->fireOnRelease == 0) {
                if (!fire) {
                    s->armed = 1;
                    break;
                }
                if (!s->armed)
                    break;
                s->armed = 0;
            } else if (!fire) {
                break;
            }
            Restart(s);
            break;
        }
        case SECST_WAIT_RELEASE:
            if (!fire)
                s->state = SECST_IDLE;
            break;
        }
        break;
    }

    if (s->ammoShown != 0xFF && fired && s->ammoShown != 0)
        s->ammoShown--;
    return fired;
}
RE_HOOK(0x004E17B0, Secondary_Update);

// Data of message 8 to a new missile.
typedef struct MissileTarget {
    u16 kind;
    u16 unk_02;
    u32 target;             // +04
    u32 unk_08;
    f32 unk_0c;             // 10
    f32 turn;               // +10
    u32 unk_14;
    u8 unk_18;
    u8 unk_19[3];
} MissileTarget;            // 0x1c

// Fires the shot of a unit of the given type from `frame`, moving with the craft. Returns the projectile's id.
u32 __fastcall Secondary_Fire(u32 unit, u32 owner, ObjBody* body, ObjBody* frame, u32 type, u32 target)
{
    u32 n = unit & 0xFF;
    Secondary* s = &g_Secondaries[n];
    u32 id = 0xFFFF;
    long double rate = 1.0f;
    if (!g_LevelHasRooms) {
        if (!g_HasGround)
            rate = 1.8666666667;    // the double 0x3feeeeef
    } else if (g_GameConfig->craftType == CRAFT_FLASH) {
        rate = 0.5f;
    }
    f32 aim = (f32)rate;
    f32 power = g_LevelPower[g_GameConfig->craftType];

    switch (type) {
    case SECONDARY_HOMING_MISSILE:
    case SECONDARY_HOMING_TORPEDO:
        if (!s->tapped) {
            u32 w = type == SECONDARY_HOMING_MISSILE ? WEAPON_MISSILE : WEAPON_TORPEDO;
            const u8 missile = type == SECONDARY_HOMING_MISSILE;
            f32 damage = hal_Rounded((long double)power * g_Value2(missile ? RE_ADDR(0x00532C48) : RE_ADDR(0x00532C60))[s->upgraded]);
            f32 speed = hal_Rounded((long double)aim * 240.0f);
            id = Weapon_Fire(w, owner, &frame->frame, g_ShotSize, 1, speed, damage);
            MissileTarget msg;
            msg.kind = WMOD_HOME;
            msg.unk_02 = 0;
            msg.target = target;
            msg.unk_08 = 0;
            msg.unk_0c = 10.0f;
            msg.turn = hal_Rounded((long double)g_Value2(missile ? RE_ADDR(0x00532C38) : RE_ADDR(0x00532C50))[s->upgraded] * aim);
            msg.unk_14 = g_Turn2(missile ? RE_ADDR(0x00532C40) : RE_ADDR(0x00532C58))[s->upgraded];
            msg.unk_18 = 0;
            msg_SendToList(id, MSG_MODIFY_SHOT, &msg);
            Sound_PlayAt(body, missile ? 0x69 : 0x6D);
            break;
        }
        s->tapped = 0;
        // fall through: a tap fires without a target
    case SECONDARY_MISSILE:
    case SECONDARY_TORPEDO:
    case SECONDARY_LOBBED_BOMB:
        if (type == SECONDARY_MISSILE) {
            f32 damage = hal_Rounded((long double)power * g_Value2(RE_ADDR(0x00532C20))[s->upgraded]);
            f32 speed = hal_Rounded((long double)aim * g_Value2(RE_ADDR(0x00532C18))[s->upgraded]);
            id = Weapon_Fire(WEAPON_MISSILE, owner, &frame->frame, g_ShotSize, 1, speed, damage);
            Sound_PlayAt(body, 0x69);
        } else if (type == SECONDARY_LOBBED_BOMB) {
            frame->vel.x = (f32)((long double)frame->frame.fwd.x * 200.0f + body->vel.x);
            frame->vel.y = (f32)((long double)frame->frame.fwd.y * 200.0f + body->vel.y);
            frame->vel.z = (f32)((long double)frame->frame.fwd.z * 200.0f + body->vel.z);
            id = Weapon_Fire(WEAPON_BOMB_13, owner, &frame->frame, g_ShotSizeSmall2, 1, 0.0f,
                    g_Value2(RE_ADDR(0x00532C78))[s->upgraded]);
            Sound_PlayAt(body, 0x6D);
        } else {
            f32 damage = hal_Rounded((long double)power * g_Value2(RE_ADDR(0x00532C30))[s->upgraded]);
            f32 speed = hal_Rounded((long double)aim * g_Value2(RE_ADDR(0x00532C28))[s->upgraded]);
            id = Weapon_Fire(WEAPON_TORPEDO, owner, &frame->frame, g_ShotSize, 1, speed, damage);
            Sound_PlayAt(body, 0x6D);
        }
        break;

    case SECONDARY_BOMB:
        frame->vel.x = (f32)((long double)body->frame.fwd.x * 50.0f + body->vel.x);
        frame->vel.y = (f32)((long double)body->frame.fwd.y * 50.0f + body->vel.y + 2.0f);
        frame->vel.z = (f32)((long double)body->frame.fwd.z * 50.0f + body->vel.z);
        id = Weapon_Fire(WEAPON_BOMB, owner, &frame->frame, g_ShotSizeSmall, 0, 0.0f,
                         (f32)((long double)power * g_Value2(RE_ADDR(0x00532C80))[s->upgraded]));
        Sound_PlayAt(body, 0x5D);
        break;

    case SECONDARY_CLUSTER:
    case SECONDARY_HOMING_CLUSTER: {
        f32 damage = hal_Rounded((long double)power * g_Value2(RE_ADDR(0x00532C70))[s->upgraded]);
        f32 speed = hal_Rounded((long double)aim * g_Value2(RE_ADDR(0x00532C68))[s->upgraded]);
        id = Weapon_Fire(WEAPON_TORPEDO_SPLIT, owner, &frame->frame, g_ShotSize, 1, speed, damage);
        if (type == SECONDARY_HOMING_CLUSTER) {
            MissileTarget msg = {0};    // Quirk: the original sets the kind only
            msg_SendToList(id, MSG_MODIFY_SHOT, &msg);
        }
        Sound_PlayAt(body, 0x61);
        break;
    }

    case SECONDARY_CHARGED: {
        f32 a, b, c, speed;
        if (g_LevelHasRooms) {
            a = 0.5f;
            b = 0.5f;
            c = 35.0f;
            speed = 200.0f;
        } else {
            a = 0.55f;
            b = 0.55f;
            c = 45.0f;
            speed = 300.0f;
        }
        long double k, v;
        if (g_GameConfig->craftType == CRAFT_FLASH) {
            v = 0.5f;
            k = 0.7f;
        } else {
            v = s->charge * (long double)0.33333334f;
            if (v > 1.0f)
                v = 1.0f;
            k = v < 0.7f ? (long double)0.7f : v;
        }
        HalVec3 size;
        size.x = hal_Rounded(k * b);
        size.y = hal_Rounded(a * k);
        size.z = hal_Rounded(c * k);
        long double damage = v + 0.1f;
        if (damage > 1.0f)
            damage = 1.0f;
        id = Weapon_Fire(0, owner, &frame->frame, &size, 1, speed, (f32)(damage * power * 20.0f));
        Sound_PlayAt(body, 0x66);
        break;
    }
    }
    return id;
}
RE_HOOK(0x004E3970, Secondary_Fire);
