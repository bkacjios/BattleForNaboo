// Movement modes of the AI objects: starting a path, hits, the per-frame dispatch and the small setters.
#include "ai/ai_local.h"
#include "ai/ai_move.h"

#define PATH(ai) (&(ai)->move.path)

// Starts the path of the level actor's path block.
u8 __fastcall AiMove_StartFromActor(AiRec* ai, LevelActor* actor)
{
    f32 scale = g_LevelHasRooms ? 1.0f : 10.0f;
    const AiPathBlock* b = Actor_GetPathBlock(actor);
    if (b == NULL)
        return 0;
    if (!AiMove_StartPathById(ai, b->pathId, hal_Rounded((long double)scale * b->speed), b->start,
                              hal_Rounded((long double)scale * b->radius), b->angle, b->bankArg))
        return 0;
    if (b->height != 0.0f && g_HasGround) {
        AiMove_ChangeFlags(ai, MOVEF_FOLLOW_GROUND | MOVEF_ALIGN, 0);
        (void)AiMove_SetHeight(ai, hal_Rounded((long double)scale * b->height));
    }
    AiPathState* m = PATH(ai);
    m->waitFlag = (u8)Ai_FlagRef(b->waitRef);
    if (m->waitFlag != 0) {
        m->speedTo = m->speed;
        m->speed = 0.0f;
        m->speedFrom = 0.0f;
    }
    return 1;
}
RE_HOOK(0x004444D0, AiMove_StartFromActor);

u8 __fastcall AiMove_StartPathById(AiRec* ai, u32 pathId, f32 speed, f32 start, f32 radius, f32 angle, f32 bankArg)
{
    if (pathId == 0 || (pathId & 0xffff) == 0xffff)
        return 0;
    AiPathDef* path = (AiPathDef*)L3d_GetById((u16)pathId);
    if (path == NULL)
        return 0;
    return AiMove_StartPath(ai, path, speed, start, radius, angle, bankArg, 1) != 0;
}
RE_HOOK(0x00444630, AiMove_StartPathById);

u8 __fastcall AiMove_StartPath(AiRec* ai, AiPathDef* path, f32 speed, f32 start, f32 radius, f32 angle, f32 bankArg,
                               u8 reset)
{
    AiPathState* m = PATH(ai);
    ai->lastMoveMode = AIMOVE_PATH;
    ai->moveMode = AIMOVE_PATH;
    m->path = path;
    m->next = NULL;
    m->spline.numPoints = path->numPoints;
    m->spline.knots = Path_Lengths(path);
    m->spline.offset = RE_AT(&Path_Lengths(path)[path->numPoints - 2], u32);
    m->point.bank = bankArg;
    m->point.segment = 0;
    m->point.cacheHandle = 0xffffffff;
    m->weaveScale = 0.0f;
    m->unk_04 = 0.0f;
    m->unk_00 = 0.0f;
    m->ends = 0;
    m->groundUp.z = 0.0f;
    m->groundUp.x = 0.0f;
    m->groundUp.y = 1.0f;
    m->speedTo = speed;
    m->speedFrom = speed;
    m->speed = speed;
    m->blending = 0;
    m->rotFlags = 0;
    m->boostFlags = 0;
    m->unk_19c = 0;
    m->unk_194 = 0;
    m->unk_196 = 0;
    m->dist = start > 1.0f ? 0.0f : hal_Rounded((long double)m->spline.knots[m->spline.numPoints - 3] * start);
    m->eventDist = path->numEvents != 0 ? Path_Events(path)[0].at : 1e7f;
    m->bankArg = bankArg;
    m->event = 0;
    m->height = 0.0f;
    ObjFrame* frame = Obj_GetFrame(ai->objId);
    Spline_Eval(&m->spline, &m->point, m->dist);
    frame->pos.x = hal_Rounded((long double)m->point.pos.x + m->path->pos.x);
    frame->pos.y = hal_Rounded((long double)m->point.pos.y + m->path->pos.y);
    frame->pos.z = hal_Rounded((long double)m->point.pos.z + m->path->pos.z);
    frame->fwd = m->point.fwd;
    const HalVec3* f = &m->point.fwd;
    const HalVec3* u = &m->point.up;
    frame->up.x = hal_Rounded((long double)f->y * u->z - (long double)u->y * f->z);
    frame->up.y = hal_Rounded((long double)f->z * u->x - (long double)f->x * u->z);
    frame->up.z = hal_Rounded((long double)u->y * f->x - (long double)f->y * u->x);
    if (reset != 0) {
        m->bankTarget = 0.0f;
        m->bankTarget2 = 0.0f;
        m->bankAngle = 0.0f;
        m->bankRate = 0.0f;
        m->bankTime = 2.0f;
        m->bobStep = 0.05f;
        m->weaveStep = 0.022f;
        m->bob = 0.5f;
        m->bobTo = 0.5f;
        m->bobTimer = 0.0f;
        m->weave = 0.0f;
        m->weaveTo = 0.0f;
        m->weaveTimer = 0.0f;
        m->bobDelta = 0.0f;
        m->weaveDelta = 0.0f;
        hal_QuatFromAxisIndex(&m->turn, 2, 0.0f);
        m->lastMove.x = 0.0f;
        m->lastMove.y = 0.0f;
        m->lastMove.z = 0.0f;
        m->maxTurn = 360.0f;
        m->bobScale = 0.0f;
        m->radius = radius;
        m->angle = angle;
        m->pos = frame->pos;
        m->jink = 0.0f;
        m->swaying = 0;
        m->swayPhase = 0.0f;
        m->swayAmp = 0.0f;
    }
    m->rollRate = 0.0f;
    m->roll = 0.0f;
    AiPath_AddUser(m->path, ai);
    // Events before the start run at once; only the orientation ones (type 0x13) do.
    while (!(m->dist < m->eventDist)) {
        LevelActor* a = L3d_GetById((u16)Path_Events(m->path)[m->event].actorId);
        if (a != NULL && a->type == PATHEVENT_TURN)
            AiPath_RunEvent(ai, (u16)Path_Events(m->path)[m->event].actorId);
        s32 i = ++m->event;
        m->eventDist = i < m->path->numEvents ? Path_Events(m->path)[i].at : 1e6f;
    }
    return 1;
}
RE_HOOK(0x004446B0, AiMove_StartPath);

u8 __fastcall AiMove_StartPathReset(AiRec* ai, AiPathDef* path, f32 speed, f32 start, f32 radius, f32 angle,
                                    f32 bankArg)
{
    return AiMove_StartPath(ai, path, speed, start, radius, angle, bankArg, 1) != 0;
}
RE_HOOK(0x00444AA0, AiMove_StartPathReset);

// As above, but the banking, weaving and offsets carry on.
u8 __fastcall AiMove_StartPathKeep(AiRec* ai, AiPathDef* path, f32 speed, f32 start, f32 radius, f32 angle,
                                   f32 bankArg)
{
    return AiMove_StartPath(ai, path, speed, start, radius, angle, bankArg, 0) != 0;
}
RE_HOOK(0x00444AE0, AiMove_StartPathKeep);

u8 __thiscall AiMove_SetBank(AiRec* ai, f32 target, f32 bobScale, f32 maxTurn)
{
    if (ai->moveMode != AIMOVE_PATH)
        return 0;
    AiPathState* m = PATH(ai);
    m->bankTarget = target;
    m->bobScale = bobScale;
    m->maxTurn = maxTurn;
    return 1;
}
RE_HOOK(0x00444B20, AiMove_SetBank);

// A sideways jink away from an offset given in the world.
void __fastcall AiMove_RandomOffset(AiRec* ai, const HalVec3* offset)
{
    AiPathState* m = PATH(ai);
    if (ai->moveMode != AIMOVE_PATH || m->jink != 0.0f)
        return;
    HalMatrix frameMtx, inverse;
    HalVec3 v;
    Frame_ToMatrix(&frameMtx, Obj_GetFrame(ai->objId), 1.0f);
    hal_MtxInverse(&inverse, &frameMtx);
    hal_MtxRotateVector(&inverse, offset, &v);
    if (v.x == 0.0f && v.y == 0.0f)
        return;
    (void)hal_VecNormalize(&v);
    long double angle = Math_Atan2(v.x, v.y);
    f32 stored = hal_Rounded(angle);
    m->jinkAngle = hal_Rounded(angle * 57.29578f);
    m->jink = hal_Rounded(hal_VecLength(offset));
    m->jinkT = 0.0f;
    m->jinkRate = 0.5f;
    m->weaveScale = hal_Rounded(Ai_Fsin((long double)stored + stored) * 45.0f + m->weaveScale);
}
RE_HOOK(0x00445070, AiMove_RandomOffset);

// Evasion of a hit: a spurt (forward or back) and a jink to the side, by the actor's dodge block.
void __fastcall AiMove_Hit(AiRec* ai, const DamageMsg* msg)
{
    AiPathState* m = PATH(ai);
    if (msg->ownerId == 0xffff)
        return;
    ObjFrame* src = Obj_GetFrame(msg->ownerId);
    if (src == NULL)
        return;
    const AiDodgeBlock* b = Actor_GetDodgeBlock(ai->actor);
    if (b == NULL)
        return;
    HalVec3 v = Ai_Delta(&src->pos, &ai->body.frame.pos);
    (void)hal_VecNormalize(&v);
    const HalVec3* f = &ai->body.frame.fwd;
    long double d = (long double)v.y * f->y + (long double)v.x * f->x + (long double)v.z * f->z;
    long double side = (long double)v.z * f->x - (long double)v.x * f->z;
    d = d + d;
    d = side < 0.0f ? 2.0f - d : d + 6.0f;
    s32 sector = ((s32)(d + 0.5f) - 4) & 7;
    if (sector != 6 && sector != 2 && b->boost > 0.0f && b->boostTime > 0.0f) {
        m->boostT = 0.0f;
        m->boostRate = hal_Rounded(1.0f / (long double)b->boostTime);
        m->boostAmount = b->boost;
        if ((u8)((sector + 2) & 7) >= 4)
            m->boostAmount = -b->boost;
        m->boostWidth = b->boostTime > 1.0f ? hal_Rounded((long double)m->boostRate * 0.5f) : 0.5f;
        m->boostFlags |= 2;
    }
    if (!(b->jink > 0.0f && b->jinkTime > 0.0f))
        return;
    f32 angle;
    if (sector >= 5)
        angle = 270.0f;
    else if (sector > 0 && sector < 4)
        angle = 90.0f;
    else
        return;
    m->jinkT = 0.0f;
    m->jink = b->jink;
    m->jinkAngle = angle;
    m->jinkRate = hal_Rounded(1.0f / (long double)b->jinkTime);
    m->jinkWidth = b->jinkTime > 2.0f ? hal_Rounded(1.0f / (long double)b->jinkTime) : 0.5f;
}
RE_HOOK(0x004451A0, AiMove_Hit);

// One frame of the object's movement.
void __thiscall AiMove_Update(AiRec* ai, f32 dt)
{
    (void)Obj_Get(ai->objId);
    switch (ai->moveMode) {
    case AIMOVE_PATH: {
        ObjBody before = ai->body;
        (void)AiMove_UpdatePath(ai, dt);
        Ai_TrackRoom(ai, &before.frame.pos);
        if (ai->threat > 0.9f && PATH(ai)->boostFlags == 0) {
            // a made-up hit by the first player
            DamageMsg msg = { .sourceId = 0xffff, .ownerId = g_PlayerObjIds[0], .kind = DAMAGE_RAM };
            AiMove_Hit(ai, &msg);
        }
        break;
    }
    case AIMOVE_ROAM:
        AiMove_UpdateRoam(ai, dt);
        break;
    case AIMOVE_ROAM_BOX:
        AiMove_UpdateRoamBox(ai, dt);
        break;
    case AIMOVE_COLLIDE: {
        GameObj* obj = Obj_Get(ai->objId);
        if (obj != NULL && obj->inst != NULL)
            (void)Body_MoveColliding(obj->id, obj->inst, &ai->body, dt, 1.8f);
        break;
    }
    case AIMOVE_CRASH: {
        ObjBody before = ai->body;
        AiMove_UpdateCrash(ai, dt);
        Ai_TrackRoom(ai, &before.frame.pos);
        break;
    }
    default:
        return;
    }
    Zone_UpdateList(ai->actor, &ai->body.frame.pos);
}
RE_HOOK(0x00445470, AiMove_Update);

u8 __fastcall AiMove_447000(AiRec* ai, u8 a, u32 b, u32 c, u32 d, u32 e)
{
    if (ai->moveMode != AIMOVE_PATH)
        return 0;
    AiPathState* m = PATH(ai);
    m->unk_194 = a;
    m->unk_19c = b;
    m->unk_195 = (u8)c;
    m->unk_196 = (u8)d;
    m->unk_198 = e;
    return 1;
}
RE_HOOK(0x00447000, AiMove_447000);

void __fastcall AiMove_ChangeFlags(AiRec* ai, u16 set, u32 clear)
{
    ai->moveFlags = (u16)((ai->moveFlags | set) & ~clear);
}
RE_HOOK(0x00447070, AiMove_ChangeFlags);

// Starts a full roll (the roll value held at 1).
void __fastcall AiMove_FullRoll(AiRec* ai)
{
    if (ai->moveMode != AIMOVE_PATH)
        return;
    PATH(ai)->rollRate = 0.0f;
    PATH(ai)->roll = 1.0f;
}
RE_HOOK(0x004470A0, AiMove_FullRoll);

// 0 stop, 1 back to the path (only if the last movement was one), 4 collide and fall.
u8 __fastcall AiMove_SetMode(AiRec* ai, u8 mode)
{
    switch (mode) {
    case AIMOVE_NONE:
        ai->body.vel.x = 0.0f;
        ai->body.vel.y = 0.0f;
        ai->body.vel.z = 0.0f;
        break;
    case AIMOVE_PATH:
        if (ai->lastMoveMode != AIMOVE_PATH) {
            (void)AiMove_SetMode(ai, AIMOVE_NONE);
            return 0;
        }
        break;
    case AIMOVE_COLLIDE:
        break;
    default:
        return 0;
    }
    ai->moveMode = mode;
    return 1;
}
RE_HOOK(0x004470D0, AiMove_SetMode);

// A new path speed, reached over `arg` seconds, or with byDist at the path distance `arg`.
void __fastcall AiMove_SetSpeed(AiRec* ai, u8 byDist, f32 speed, f32 arg)
{
    AiPathState* m = PATH(ai);
    if (ai->moveMode != AIMOVE_PATH)
        return;
    m->speedTo = speed;
    if (speed == m->speed)
        return;
    m->speedFrom = m->speed;
    if (byDist == 0) {
        m->blendT = 0.0f;
        m->blendByDist = 0;
        m->blendRate = arg > 0.0f ? hal_Rounded(1.0f / (long double)arg) : 1e9f;
    } else {
        long double span = (long double)arg - m->dist;
        if (span <= 0.0f) {
            m->blendT = 0.0f;
            m->blendByDist = 0;
            m->blendRate = 1e9f;
        } else {
            m->blendByDist = 1;
            m->blendRate = hal_Rounded(span);
            m->blendT = arg;
        }
    }
    m->blending = 1;
}
RE_HOOK(0x00447150, AiMove_SetSpeed);

x87_ret __fastcall AiMove_GetSpeed(AiRec* ai)
{
    return ai->moveMode == AIMOVE_PATH ? PATH(ai)->speed : 0.0f;
}
RE_HOOK(0x00447290, AiMove_GetSpeed);

void __fastcall AiMove_Stop(AiRec* ai)
{
    ai->moveMode = AIMOVE_NONE;
}
RE_HOOK(0x004472C0, AiMove_Stop);

// Height above the ground the path is followed at; returns the old one.
x87_ret __thiscall AiMove_SetHeight(AiRec* ai, f32 height)
{
    f32 old = 0.0f;
    if (!g_HasGround)
        return 0.0f;
    if (ai->moveMode == AIMOVE_PATH) {
        old = PATH(ai)->height;
        // Quirk: a height of 0 clears the two ground flags.
        if (height == 0.0f)
            AiMove_ChangeFlags(ai, 0, MOVEF_FOLLOW_GROUND | MOVEF_ALIGN);
        else
            AiMove_ChangeFlags(ai, MOVEF_FOLLOW_GROUND | MOVEF_ALIGN, 0);
        PATH(ai)->height = height;
    }
    return old;
}
RE_HOOK(0x004472E0, AiMove_SetHeight);

// Starts a vertical sway of the path.
u8 __fastcall AiMove_SetSway(AiRec* ai, u32 kind, f32 amp, f32 period, f32 phase)
{
    if (ai->moveMode == AIMOVE_PATH) {
        AiPathState* m = PATH(ai);
        m->swayKind = (u8)kind;
        m->swaying = 1;
        if (kind == 0)
            m->swayPhase = phase;
        else if (kind == 1)
            m->swayPhase = hal_Rounded(Ai_Fmod((long double)phase + 0.166667f, 1.0));
        m->swayAmp = amp;
        m->swayRate = hal_Rounded(1.0f / (long double)period);
    }
    return 1;
}
RE_HOOK(0x004473A0, AiMove_SetSway);
