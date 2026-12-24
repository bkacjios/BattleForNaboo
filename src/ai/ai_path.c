// Following a path: its events, the branch at its end, and the banking, weaving and offsets around it.
#include "ai/ai_local.h"
#include "ai/ai_move.h"
#include "main/frame_step.h"

static inline u8 Ai_FlagSet(s32 v)
{
    if (v > 0 && v < 0x80)
        return (g_LevelFlags[(v >> 5) & 3] & (1u << (v & 0x1f))) != 0;
    // Quirk: the fixed references go through Ai_IsTwo.
    return Ai_IsTwo(v - 0x80);
}

static void Ai_ChangeLevelFlag(u32 ref, u32 op)
{
    if (ref == 0 || (ref & 0xffff) == 0xffff || (ref & 0xffff0000) != 0x20000 || (ref & 0x7f) == 0)
        return;
    u32 v = ref & 0x7f;
    u32* word = &g_LevelFlags[(v >> 5) & 3];
    u32 bit = 1u << (v & 0x1f);
    if (op == 0)
        *word &= ~bit;
    else if (op == 1)
        *word |= bit;
    else if (op == 2)
        *word ^= bit;
}

static void Ai_AddToCounter(u32 ref, u32 add)
{
    if (ref == 0 || (ref & 0xffff) == 0xffff || (ref & 0xffff0000) != 0x30000 || (ref & 0x7f) == 0)
        return;
    g_LevelCounters[ref & 0x7f] += add;
}

// The index of the path's next event that names actorId, or numEvents.
static s32 AiPath_FindEvent(const AiPathState* m, u32 actorId)
{
    s32 i = m->event;
    while (i < m->path->numEvents && Path_Events(m->path)[i].actorId != actorId)
        i++;
    return i;
}

void __fastcall AiPath_RunEvent(AiRec* ai, u16 actorId)
{
    AiPathState* m = &ai->move.path;
    AiEventActor* a = (AiEventActor*)L3d_GetById(actorId);
    if (a == NULL)
        return;
    s32 v = Ai_FlagRef(a->flagRef);
    if (v != 0 && !Ai_FlagSet(v))
        return;
    u32 ref = a->counterRef;
    if (ref != 0 && (ref & 0xffff) != 0xffff && (ref & 0xffff0000) == 0x30000 && (ref & 0x7f) != 0
        && g_LevelCounters[ref & 0x7f] < a->counterMin)
        return;
    switch (a->type) {
    case PATHEVENT_FLAGS:
        Ai_ChangeLevelFlag(a->a.u, a->b.u);
        Ai_AddToCounter(a->c.u, a->d.u);
        if (a->e.u != 0)
            (void)Script_Run((u8*)a + a->e.u, 1, a, ai->actor);
        break;
    case PATHEVENT_SPEED: {
        f32 speed;
        if (a->b.u != 0)
            speed = hal_Rounded((long double)a->a.f * m->speed);
        else if (g_LevelHasRooms)
            speed = a->a.f;
        else
            speed = hal_Rounded((long double)a->a.f * 10.0f);
        if (a->d.u == 0) {
            AiMove_SetSpeed(ai, 0, speed, a->c.f);
        } else {
            s32 i = AiPath_FindEvent(m, a->d.u);
            if (i < m->path->numEvents)
                AiMove_SetSpeed(ai, 1, speed, Path_Events(m->path)[i].at);
        }
        break;
    }
    case PATHEVENT_TURN: {
        if (a->b.u != 0)
            break;
        m->rotFrom = m->rotTo;
        u8 flags = m->rotFlags & ~(PATHROT_FROM_PATH | PATHROT_TO_PATH);
        m->rotFlags = flags;
        if (a->a.u != 0) {
            m->rotFlags = flags | PATHROT_TO_PATH;     // turn back to the path's own orientation
        } else {
            if (flags == 0)
                m->rotFlags = PATHROT_FROM_PATH;
            HalMatrix mtx;
            hal_MtxSetRotX(&mtx, a->euler.x);
            hal_MtxRotateY(&mtx, a->euler.y);
            hal_MtxRotateZ(&mtx, a->euler.z);
            hal_QuatFromMtx(&mtx, &m->rotTo);
        }
        flags = m->rotFlags;
        if (a->d.u == 0) {
            m->rotRate = a->c.f != 0.0f ? hal_Rounded(1.0f / (long double)a->c.f) : 1e9f;
            m->rotT = 0.0f;
            flags &= ~2;
        } else {
            s32 i = AiPath_FindEvent(m, a->d.u);
            if (i >= m->path->numEvents)
                return;
            long double span = (long double)Path_Events(m->path)[i].at - m->dist;
            if (span > 0.0f) {
                m->rotRate = hal_Rounded(span);
                m->rotT = Path_Events(m->path)[i].at;
                flags |= 2;
            } else {
                m->rotRate = 1e9f;
                m->rotT = 0.0f;
                flags &= ~2;
            }
        }
        m->rotFlags = (flags & ~PATHROT_HOLD) | PATHROT_ACTIVE;
        break;
    }
    }
}
RE_HOOK(0x00444B70, AiPath_RunEvent);

static void AiPath_RotateBy(const HalQuat* q, HalVec3* v)
{
    HalVec3 t;
    hal_QuatRotateVector(q, v, &t);
    *v = t;
}

// One frame along the path. Always returns 0.
u8 __thiscall AiMove_UpdatePath(AiRec* ai, f32 dt)
{
    AiPathState* m = &ai->move.path;
    ObjBody* body = (ObjBody*)Obj_GetFrame(ai->objId);
    ObjFrame* frame = &body->frame;
    HalVec3 prev = m->pos;

    if (m->waitFlag != 0 && Ai_FlagSet(m->waitFlag)) {
        m->waitFlag = 0;
        m->blending = 1;
        m->blendByDist = 0;
        m->blendT = 0.0f;
        m->blendRate = 1.0f;
    }
    if (m->blending != 0) {
        long double t;
        if (m->blendByDist == 0) {
            t = (long double)dt * m->blendRate + m->blendT;
            m->blendT = hal_Rounded(t);
        } else {
            t = (m->blendRate - ((long double)m->blendT - m->dist)) / m->blendRate;
        }
        if (!(t < 1.0f)) {
            m->speed = m->speedTo;
            m->blending = 0;
        } else {
            m->speed = hal_Rounded(((long double)m->speedTo - m->speedFrom) * t + m->speedFrom);
        }
    }
    if (m->rotFlags != 0 && !(m->rotFlags & PATHROT_BY_DISTANCE))
        m->rotT = hal_Rounded((long double)dt * m->rotRate + m->rotT);

    f32 step = hal_Rounded((long double)dt * m->speed);
    if (m->boostFlags & 2) {
        long double t = (long double)dt * m->boostRate + m->boostT;
        f32 stored = hal_Rounded(t);
        m->boostT = stored;
        if (!(t < 1.0f))
            m->boostFlags &= ~2;
        else
            step = hal_Rounded(((long double)AiMove_EaseCurve(stored, m->boostWidth) * m->boostAmount + 1.0f) * step);
    }
    while (!((long double)step + m->dist < m->eventDist)) {
        AiPath_RunEvent(ai, (u16)Path_Events(m->path)[m->event].actorId);
        s32 i = ++m->event;
        m->eventDist = i < m->path->numEvents ? Path_Events(m->path)[i].at : 1e6f;
    }
    long double dist = (long double)step + m->dist;
    m->dist = hal_Rounded(dist);

    if (dist > m->spline.knots[m->spline.numPoints - 3]) {
        m->ends++;
        AiPathDef* def = m->path;
        Ai_AddToCounter(def->endCounterRef, def->endCounterAdd);
        Ai_ChangeLevelFlag(def->endFlagRef, def->endFlagOp);
        if (def->endScript != 0)
            (void)Script_Run((u8*)def + def->endScript, 1, def, ai->actor);
        AiPath_RemoveUser(m->path, ai);
        if (m->next == NULL && !AiPath_ChooseNext(ai, m)) {
            ai->flags = (ai->flags & ~2u) | 4;
            return 0;
        }
        AiPathDef* next = m->next;
        m->dist = hal_Rounded((long double)m->dist - m->spline.knots[m->spline.numPoints - 3]);
        m->path = next;
        m->next = NULL;
        m->spline.numPoints = next->numPoints;
        m->spline.knots = Path_Lengths(next);
        m->point.segment = 0;
        m->spline.offset = RE_AT(&Path_Lengths(next)[m->spline.numPoints - 2], u32);
        if (Obj_Get(ai->objId) != NULL) {
            ModelInst* inst = Obj_Get(ai->objId)->inst;
            if (inst != NULL)
                inst->flags &= 0xfc7f;
        }
        AiPath_AddUser(m->path, ai);
        m->event = 0;
        m->eventDist = m->path->numEvents != 0 ? Path_Events(m->path)[0].at : 1e7f;
    }

    Spline_Eval(&m->spline, &m->point, m->dist);
    m->pos.x = hal_Rounded((long double)m->point.pos.x + m->path->pos.x);
    m->pos.y = hal_Rounded((long double)m->point.pos.y + m->path->pos.y);
    m->pos.z = hal_Rounded((long double)m->point.pos.z + m->path->pos.z);

    if (!(ai->moveFlags & MOVEF_OWN_ORIENTATION)) {
        if (m->rotFlags != 0) {
            if (m->rotFlags & PATHROT_HOLD) {
                Frame_SetQuat(frame, &m->rotTo);
            } else {
                if (m->rotFlags & PATHROT_FROM_PATH)
                    AiQuat_FromDirUp(&m->rotFrom, &m->point.fwd, &m->point.up);
                else if (m->rotFlags & PATHROT_TO_PATH)
                    AiQuat_FromDirUp(&m->rotTo, &m->point.fwd, &m->point.up);
                long double t = m->rotT;
                if (m->rotFlags & PATHROT_BY_DISTANCE)
                    t = (m->rotRate - (t - m->dist)) / m->rotRate;
                f32 stored = hal_Rounded(t);
                if (!(t < 1.0f)) {
                    if (m->rotFlags & PATHROT_TO_PATH)
                        m->rotFlags = 0;
                    else
                        m->rotFlags = (m->rotFlags & ~(PATHROT_FROM_PATH | PATHROT_TO_PATH)) | PATHROT_HOLD;
                    Frame_SetQuat(frame, &m->rotTo);
                } else {
                    HalQuat q;
                    hal_QuatSlerp(&m->rotFrom, &m->rotTo, stored, &q);
                    Frame_SetQuat(frame, &q);
                }
            }
        } else {
            const HalVec3* f = &m->point.fwd;
            const HalVec3* u = &m->point.up;
            frame->fwd = *f;
            frame->up.x = hal_Rounded((long double)f->y * u->z - (long double)u->y * f->z);
            frame->up.y = hal_Rounded((long double)f->z * u->x - (long double)f->x * u->z);
            frame->up.z = hal_Rounded((long double)u->y * f->x - (long double)f->y * u->x);
        }
    }

    body->vel.x = hal_Rounded(((long double)m->pos.x - prev.x) / dt);
    body->vel.y = hal_Rounded(((long double)m->pos.y - prev.y) / dt);
    body->vel.z = hal_Rounded(((long double)m->pos.z - prev.z) / dt);

    if (m->radius > 0.0f) {
        HalVec3 off = { 0.0f, m->radius, 0.0f }, r;
        HalQuat q;
        hal_QuatFromUnitAxisAngle(&q, &frame->fwd, -m->angle);
        hal_QuatRotateVector(&q, &off, &r);
        frame->pos.x = hal_Rounded((long double)r.x + m->pos.x);
        frame->pos.y = hal_Rounded((long double)r.y + m->pos.y);
        frame->pos.z = hal_Rounded((long double)r.z + m->pos.z);
    } else {
        frame->pos = m->pos;
    }
    if (m->jink > 0.0f) {
        long double t = (long double)dt * m->jinkRate + m->jinkT;
        f32 stored = hal_Rounded(t);
        m->jinkT = stored;
        if (t < 1.0f) {
            HalVec3 off = { 0.0f, 0.0f, 0.0f }, r;
            HalQuat q;
            off.y = hal_Rounded(-((long double)AiMove_EaseCurve(stored, m->jinkWidth) * m->jink));
            hal_QuatFromUnitAxisAngle(&q, &frame->fwd, m->jinkAngle);
            hal_QuatRotateVector(&q, &off, &r);
            frame->pos.x = hal_Rounded((long double)r.x + frame->pos.x);
            frame->pos.y = hal_Rounded((long double)r.y + frame->pos.y);
            frame->pos.z = hal_Rounded((long double)r.z + frame->pos.z);
        } else {
            m->jink = 0.0f;
        }
    }

    AiMove_PathSpline(ai, m, frame, dt);

    if (m->roll != 0.0f || m->rollRate != 0.0f) {
        if (m->rollRate > 0.0f) {
            long double r = (long double)dt * m->rollRate + m->roll;
            m->roll = hal_Rounded(r);
            if (r > 1.0f) {
                m->roll = 1.0f;
                m->rollRate = 0.0f;
            }
        } else if (m->rollRate < 0.0f) {
            long double r = (long double)dt * m->rollRate + m->roll;
            m->roll = hal_Rounded(r);
            if (r < 0.0f) {
                m->roll = 0.0f;
                m->rollRate = 0.0f;
            }
        }
        HalVec3 side;
        HalQuat q;
        hal_VecCross(&side, &frame->up, &frame->fwd);
        f32 c = hal_Rounded(Ai_Fcos((long double)m->roll * 3.1415927410125732));
        hal_QuatFromUnitAxisAngle(&q, &side, hal_Rounded((long double)Math_Acos(c) * 57.29578f * 0.5f));
        AiPath_RotateBy(&q, &frame->fwd);
        AiPath_RotateBy(&q, &frame->up);
    }

    f32 height;
    if (m->swaying != 0) {
        long double p = (long double)dt * m->swayRate + m->swayPhase;
        m->swayPhase = hal_Rounded(p);
        if (p > 1.0f)
            m->swayPhase = hal_Rounded(p - 1.0f);
        if (m->swayKind == 0)
            height = hal_Rounded(m->height - Ai_Fsin((long double)m->swayPhase * 6.2831854820251465) * m->swayAmp);
        else if (m->swayKind == 1)
            height = hal_Rounded(m->height - (Ai_Fsin((long double)m->swayPhase * 3.1415927410125732) * m->swayAmp
                                              - (long double)m->swayAmp * 0.5f));
        else
            height = hal_Rounded((long double)m->height - 0.0f);
    } else {
        height = m->height;
    }

    if (ai->moveFlags & MOVEF_FOLLOW_GROUND) {
        if (!(ai->moveFlags & MOVEF_ALIGN)) {
            frame->pos.y = hal_Rounded((long double)Terrain_SurfaceHeight(NULL, frame->pos.x, frame->pos.z) - height);
            return 0;
        }
        CollideHit hit;
        frame->pos.y = hal_Rounded((long double)Terrain_SurfaceHeight(&hit, frame->pos.x, frame->pos.z) - height);
        // The smoothed normal turns towards the ground's at 30 degrees a second.
        long double a = (long double)Math_Acos(hal_Rounded(hal_VecDot(&m->groundUp, &hit.normal))) * 57.29578f;
        f32 angle = hal_Rounded(a);
        if (a > 0.0001f) {
            long double limit = (long double)dt * 30.0f;
            if (angle > limit)
                angle = hal_Rounded(limit);
            HalVec3 side;
            HalQuat q;
            hal_VecCross(&side, &m->groundUp, &hit.normal);
            hal_QuatFromAxisAngle(&q, &side, angle);
            AiPath_RotateBy(&q, &m->groundUp);
        } else {
            m->groundUp = hit.normal;
        }
        a = (long double)Math_Acos(hal_Rounded(hal_VecDot(&m->groundUp, &frame->up))) * 57.29578f;
        angle = hal_Rounded(a);
        if (a > 0.0001f) {
            HalVec3 side;
            HalQuat q;
            hal_VecCross(&side, &frame->up, &m->groundUp);
            hal_QuatFromAxisAngle(&q, &side, angle);
            AiPath_RotateBy(&q, &frame->fwd);
            AiPath_RotateBy(&q, &frame->up);
        }
    } else {
        frame->pos.y = hal_Rounded((long double)height + frame->pos.y);
    }
    return 0;
}
RE_HOOK(0x00445630, AiMove_UpdatePath);

// Picks the next path at the end of one. Returns 0 only when the path allows no branch at all.
u8 __fastcall AiPath_ChooseNext(AiRec* ai, AiPathState* m)
{
    (void)ai;
    if (m->path->noBranch != 0)
        return 0;
    u32 random[4];
    s32 n = 0;
    u8 take = 0;
    for (s32 i = 0; i < 4; i++) {
        const AiPathBranch* b = &m->path->branches[i];
        if (b->pathId == 0 || (b->pathId & 0xffff) == 0xffff)
            continue;
        s32 flag = Ai_FlagRef(b->flagRef);
        if (flag != 0) {
            if (!Ai_FlagSet(flag))
                continue;
            take = 1;
        }
        u32 ref = b->counterRef;
        if (ref != 0 && (ref & 0xffff) != 0xffff && (ref & 0xffff0000) == 0x30000 && (ref & 0x7f) != 0) {
            s32 value = g_LevelCounters[ref & 0x7f];
            switch (b->op) {
            case 0: take = value >= b->count; break;
            case 1: take = value > b->count; break;
            case 2: take = value == b->count; break;
            case 3: take = value != b->count; break;
            case 4: take = value < b->count; break;
            case 5: take = value <= b->count; break;
            }
            if (!take)
                continue;
        } else if (!take) {
            random[n++] = b->pathId;
            continue;
        }
        m->next = (AiPathDef*)L3d_GetById((u16)b->pathId);
        if (m->next != NULL)
            return 1;
        take = 0;
    }
    if (n > 0) {
        s32 i = (s32)((long double)Random_Float() * n);
        if (i >= n)
            i = n - 1;
        m->next = (AiPathDef*)L3d_GetById((u16)random[i]);
        if (m->next != NULL)
            return 1;
    }
    m->next = m->path;      // round again
    return 1;
}
RE_HOOK(0x00446420, AiPath_ChooseNext);

// The banking, the bob up and down and the weave about the direction, added to the frame.
void __fastcall AiMove_PathSpline(AiRec* ai, AiPathState* m, ObjFrame* frame, f32 dt)
{
    (void)ai;
    ObjBody* body = (ObjBody*)frame;
    if (m->bankTarget == 0.0f && m->bankTarget2 == 0.0f && m->bankAngle == 0.0f) {
        hal_QuatFromAxisIndex(&m->turn, 2, 0.0f);
        m->lastMove.x = 0.0f;
        m->lastMove.y = 0.0f;
        m->lastMove.z = 0.0f;
        return;
    }
    f32 target = m->bankTarget2 != 0.0f ? m->bankTarget2 : m->bankTarget;
    if (target != m->bankAngle) {
        if (m->bankRate == 0.0f) {
            if (m->bankTime == 0.0f)
                m->bankRate = 100000.0f;
            else
                m->bankRate = hal_Rounded(__builtin_fabsl((long double)target - m->bankAngle) / m->bankTime);
        }
        long double v;
        if (target > m->bankAngle) {
            v = (long double)dt * m->bankRate + m->bankAngle;
            m->bankAngle = hal_Rounded(v);
            if (v > (long double)target - 0.01f) {
                m->bankAngle = target;
                m->bankRate = 0.0f;
            }
        } else {
            v = m->bankAngle - (long double)dt * m->bankRate;
            m->bankAngle = hal_Rounded(v);
            if (v < (long double)target + 0.01f) {
                m->bankAngle = target;
                m->bankRate = 0.0f;
            }
        }
    }

    long double timer = (long double)m->bobTimer - dt;
    m->bobTimer = hal_Rounded(timer);
    if (timer <= 0.0f) {
        m->bobTimer = 120.0f;
        long double r = __builtin_fabsl(((long double)Random_Float() - 0.5f) * 0.8f) + 0.10000000149011612;
        if (m->bobDelta > 0.0f) {
            r = m->bobTo - r;
            m->bobTo = hal_Rounded(r);
            if (r < 0.0f)
                m->bobTo = 0.0f;
        } else {
            r = r + m->bobTo;
            m->bobTo = hal_Rounded(r);
            if (r > 1.0f)
                m->bobTo = 1.0f;
        }
        f32 from = m->bob;
        m->bobPhase = 0.0f;
        m->bobFrom = from;
        m->bobDelta = hal_Rounded((long double)m->bobTo - from);
    }
    if (m->bob != m->bobTo) {
        // Quirk: the phases step once a frame, whatever dt is.
#ifdef RE_ENHANCEMENTS
        long double p = (long double)m->speed * 0.25f * m->bobStep * g_FrameSteps + m->bobPhase;
#else
        long double p = (long double)m->speed * 0.25f * m->bobStep + m->bobPhase;
#endif
        m->bobPhase = hal_Rounded(p);
        if (p < 1.0f) {
            m->bob = hal_Rounded((1.0f - Ai_Fcos(p * 3.1415927410125732)) * m->bobDelta * 0.5f + m->bobFrom);
        } else {
            m->bob = m->bobTo;
            m->bobTimer = 0.0f;
        }
    } else {
        m->bobTimer = 0.0f;
    }

    timer = (long double)m->weaveTimer - dt;
    m->weaveTimer = hal_Rounded(timer);
    if (timer <= 0.0f) {
        u8 negative = m->weaveDelta < 0.0f;
        m->weaveTimer = 120.0f;
        long double r = __builtin_fabsl(((long double)Random_Float() - 0.5f) * 340.0f) + 10.0;
        if (!negative)
            r = -r;
        f32 turn = hal_Rounded(r);
        long double v = Ai_Fmod((long double)m->speed * 0.25f * turn + m->weave + 360.0f, 360.0);
        m->weavePhase = 0.0f;
        m->weaveTo = hal_Rounded(v);
        f32 old = m->weave;
        m->weaveFrom = old;
        f32 span = hal_Rounded(__builtin_fabsl(v - old));
        if (span > 180.0f)
            span = hal_Rounded((long double)360.0f - span);
        long double check = Ai_Fmod((long double)old + span, 360.0);
        if (check < (long double)m->weaveTo - 1.0f)
            m->weaveDelta = hal_Rounded((long double)span * -1.0f);
        else if (check > (long double)m->weaveTo + 1.0f)
            m->weaveDelta = hal_Rounded((long double)span * -1.0f);
        else
            m->weaveDelta = span;
    }
    if (m->weave != m->weaveTo) {
#ifdef RE_ENHANCEMENTS
        long double p = (long double)m->weaveStep * g_FrameSteps + m->weavePhase;
#else
        long double p = (long double)m->weaveStep + m->weavePhase;
#endif
        m->weavePhase = hal_Rounded(p);
        if (p < 1.0f) {
            m->weave = hal_Rounded((1.0f - Ai_Fcos(p * 3.1415927410125732)) * m->weaveDelta * 0.5f + m->weaveFrom);
        } else {
            m->weave = m->weaveTo;
            m->weaveTimer = 0.0f;
        }
    } else {
        m->weaveTimer = 0.0f;
    }

    long double a = Ai_Fmod(m->weave, 360.0);
    m->weave = hal_Rounded(a);
    HalVec3 v = { 0.0f, 0.0f, 0.0f }, off;
    f32 height = hal_Rounded(Ai_Fcos((long double)m->bob * 3.1415927410125732) * m->bankAngle);
    long double x = (long double)m->speed * 0.25f;
    long double bank = x * m->bobScale * m->weaveScale;
    long double amp = bank < 90.0f ? Ai_Fcos(bank * 0.017453292f) * height : 0.0L;
    v.y = hal_Rounded(x * amp);

    HalQuat q;
    hal_QuatFromUnitAxisAngle(&q, &frame->fwd, hal_Rounded(-a));
    hal_QuatRotateVector(&q, &v, &off);
    frame->pos.x = hal_Rounded((long double)off.x + frame->pos.x);
    frame->pos.y = hal_Rounded((long double)off.y + frame->pos.y);
    frame->pos.z = hal_Rounded((long double)off.z + frame->pos.z);

    // The bank follows the change of the movement: velocity plus offset.
    long double wx = (long double)off.x + body->vel.x;
    HalVec3 move, change;
    move.x = hal_Rounded(wx);
    move.y = hal_Rounded((long double)off.y + body->vel.y);
    move.z = hal_Rounded((long double)off.z + body->vel.z);
    change.x = hal_Rounded(wx - m->lastMove.x);
    change.y = hal_Rounded((long double)move.y - m->lastMove.y);
    change.z = hal_Rounded((long double)move.z - m->lastMove.z);
    m->lastMove.y = move.y;
    m->lastMove.z = move.z;
    m->lastMove.x = hal_Rounded(wx);
    if (!((long double)hal_VecLength(&move) > 1e-05f))
        return;
    if (!((long double)hal_VecLength(&change) > 1e-05f))
        return;
    (void)hal_VecNormalize(&move);
    (void)hal_VecNormalize(&change);
    HalVec3 axis;
    hal_VecCross(&axis, &change, &frame->fwd);
    long double turn = (long double)Math_Acos(hal_Rounded(hal_VecDot(&move, &frame->fwd))) * 57.29578f;
    f32 deg = hal_Rounded(turn * ((long double)m->speed * 0.25f));
    HalQuat want;
    hal_QuatFromUnitAxisAngle(&want, &axis, -deg);
    if (deg > m->maxTurn) {
        HalQuat limited;
#ifdef RE_ENHANCEMENTS
        hal_QuatSlerp(&m->turn, &want, Frame_Blend(m->maxTurn / deg, g_FrameSteps), &limited);
#else
        hal_QuatSlerp(&m->turn, &want, hal_Rounded((long double)m->maxTurn / deg), &limited);
#endif
        want = limited;
    }
    m->turn = want;
    AiPath_RotateBy(&want, &frame->fwd);
    AiPath_RotateBy(&want, &frame->up);
    Frame_Orthonormalize(frame);
}
RE_HOOK(0x00446680, AiMove_PathSpline);

// 0..1 and back over t = 0..1: eases in and out over `width` at each end, a plain cosine from width 0.5 on.
x87_ret __stdcall AiMove_EaseCurve(f32 t, f32 width)
{
    if (width < 0.5f) {
        if (t < width)
            return (1.0f - Ai_Fcos((long double)t / width * 3.1415927410125732)) * 0.5f;
        long double rest = 1.0f - (long double)width;
        if (t > rest)
            return (1.0f - Ai_Fcos(((t - rest) / width + 1.0) * 3.1415927410125732)) * 0.5f;
        return 1.0f;
    }
    return (1.0f - Ai_Fcos((long double)t * 6.2831854820251465)) * 0.5f;
}
RE_HOOK(0x00446F20, AiMove_EaseCurve);
