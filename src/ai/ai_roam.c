// Roaming without a path: within a radius (mode 2) or a box (mode 3), turning back at the edge.
#include "ai/ai_local.h"
#include "ai/ai_move.h"

#define ROAM(ai) (&(ai)->move.roam)

static void AiRoam_Init(AiRec* ai, AiRoamArea* area, f32 speed, f32 turnRate)
{
    AiRoamState* m = ROAM(ai);
    m->dir = Obj_GetFrame(ai->objId)->fwd;
    m->area = area;
    m->speed = speed;
    m->turnRate = turnRate;
    m->turnBase = turnRate;
    m->turned = 0;
    m->turning = 0;
    m->timer = 0.0f;
    m->periodVar = 0.0f;
    m->period = 0.0f;
    m->angleVar = 0.0f;
    m->angle = 0.0f;
    m->randomRate = 0.0f;
}

// The random turns of a roaming object.
static void AiRoam_SetTurns(AiRec* ai, f32 period, f32 periodVar, f32 angle, f32 angleVar, f32 rate)
{
    AiRoamState* m = ROAM(ai);
    m->period = period;
    m->periodVar = periodVar;
    m->angle = angle;
    m->angleVar = angleVar;
    m->randomRate = rate;
    m->timer = 0.0f;
}

u8 __fastcall AiMove_StartRoam(AiRec* ai, AiRoamArea* area, f32 speed, f32 turnRate)
{
    ai->moveMode = AIMOVE_ROAM;
    AiRoam_Init(ai, area, speed, turnRate);
    return 1;
}
RE_HOOK(0x00447430, AiMove_StartRoam);

u8 __fastcall AiMove_SetRoamTurns(AiRec* ai, u32 unused, f32 period, f32 periodVar, f32 angle, f32 angleVar,
                                  f32 rate)
{
    (void)unused;
    if (ai->moveMode != AIMOVE_ROAM)
        return 0;
    AiRoam_SetTurns(ai, period, periodVar, angle, angleVar, rate);
    return 1;
}
RE_HOOK(0x004474C0, AiMove_SetRoamTurns);

// Turns back by 180 degrees, to the wanted direction's opposite.
static void AiRoam_TurnBack(AiRoamState* m, ObjFrame* frame, HalVec3* toCentre)
{
    HalQuat q;
    HalVec3 r;
    hal_QuatFromUnitAxisAngle(&q, toCentre, 180.0f);
    hal_QuatRotateVector(&q, &frame->fwd, toCentre);
    r = *toCentre;
    m->turning = 1;
    m->dir.x = -r.x;
    m->dir.y = -r.y;
    m->dir.z = -r.z;
    m->turned = 0;
    m->turnRate = m->turnBase;
}

// Turns to the direction mirrored past the one to the centre.
static void AiRoam_TurnIn(AiRoamState* m, ObjFrame* frame, const HalVec3* toCentre, f32 angle)
{
    HalVec3 axis;
    HalQuat q;
    hal_VecCross(&axis, toCentre, &frame->fwd);
    hal_QuatFromAxisAngle(&q, &axis, hal_Rounded((long double)180.0f - angle));
    hal_QuatRotateVector(&q, &frame->fwd, &m->dir);
    m->turning = 1;
    m->turned = 0;
    m->turnRate = m->turnBase;
}

static void AiRoam_RandomTurn(AiRoamState* m, ObjFrame* frame, f32 dt)
{
    if (m->period == 0.0f) {
        m->turned = 0;
        return;
    }
    long double t = (long double)m->timer - dt;
    m->timer = hal_Rounded(t);
    if (!m->turning && t <= 0.0f) {
        long double v = ((long double)Random_Float() - 0.5f) * m->periodVar;
        m->timer = hal_Rounded(__builtin_fabsl(v + v) + m->period);
        v = ((long double)Random_Float() - 0.5f) * m->angleVar;
        f32 angle = hal_Rounded(__builtin_fabsl(v + v) + m->angle);
        if (!(Random_Next() & 1))
            angle = -angle;
        HalQuat q;
        hal_QuatFromUnitAxisAngle(&q, &frame->up, angle);
        hal_QuatRotateVector(&q, &frame->fwd, &m->dir);
        m->turning = 1;
        m->turnRate = m->randomRate;
    }
    m->turned = 0;
}

// Turns the frame towards the wanted direction and moves it; returns through the frame.
static void AiRoam_Move(AiRec* ai, AiRoamState* m, ObjBody* body, f32 dt)
{
    ObjFrame* frame = &body->frame;
    f32 maxTurn = hal_Rounded((long double)dt * m->turnRate * 30.0f);
    if (ai->moveFlags & MOVEF_FOLLOW_GROUND) {
        m->dir.y = 0.0f;
        (void)hal_VecNormalize(&m->dir);
    }
    if (m->turning) {
        long double a = (long double)Math_Acos(hal_Rounded(hal_VecDot(&m->dir, &frame->fwd))) * 57.29578f;
        f32 angle = hal_Rounded(a);
        if (a > 0.01f) {
            HalVec3 axis, r;
            HalQuat q;
            hal_VecCross(&axis, &frame->fwd, &m->dir);
            if (angle > maxTurn)
                angle = maxTurn;
            hal_QuatFromAxisAngle(&q, &axis, angle);
            hal_QuatRotateVector(&q, &frame->fwd, &r);
            frame->fwd = r;
            hal_QuatRotateVector(&q, &frame->up, &r);
            frame->up = r;
            Frame_Orthonormalize(frame);
        } else {
            frame->fwd = m->dir;
            m->turning = 0;
            m->turned = 1;
        }
    }
    body->vel.x = hal_Rounded((long double)m->speed * frame->fwd.x);
    body->vel.y = hal_Rounded((long double)frame->fwd.y * m->speed);
    body->vel.z = hal_Rounded((long double)frame->fwd.z * m->speed);
    long double x = (long double)dt * body->vel.x + frame->pos.x;
    f32 fx = hal_Rounded(x);
    frame->pos.x = fx;
    frame->pos.y = hal_Rounded((long double)dt * body->vel.y + frame->pos.y);
    f32 fz = hal_Rounded((long double)dt * body->vel.z + frame->pos.z);
    frame->pos.z = fz;
    if (ai->moveFlags & MOVEF_FOLLOW_GROUND)
        frame->pos.y = hal_Rounded(Terrain_Height(0, fx, fz));
}

void __thiscall AiMove_UpdateRoam(AiRec* ai, f32 dt)
{
    AiRoamState* m = ROAM(ai);
    ObjBody* body = (ObjBody*)Obj_GetFrame(ai->objId);
    ObjFrame* frame = &body->frame;
    const AiRoamArea* area = m->area;
    // where it is heading from the centre
    HalVec3 delta;
    delta.x = hal_Rounded((long double)frame->pos.x + body->vel.x - area->pos.x);
    delta.y = hal_Rounded((long double)body->vel.y + frame->pos.y - area->pos.y);
    delta.z = hal_Rounded((long double)body->vel.z + frame->pos.z - area->pos.z);
    long double len = hal_VecLength(&delta);
    if (len == 0.0f)
        len = 1.0f;
    HalVec3 toCentre;
    toCentre.x = hal_Rounded(delta.x / len);
    toCentre.y = hal_Rounded(delta.y / len);
    toCentre.z = hal_Rounded(delta.z / len);
    f32 angle = hal_Rounded((long double)Math_Acos(hal_Rounded(hal_VecDot(&toCentre, &frame->fwd))) * 57.29578f);
    len = hal_VecLength(&delta);
    if (!(len < m->area->radius)) {
        if (!m->turning) {
            if (!m->turned)
                AiRoam_TurnBack(m, frame, &toCentre);
            else if (angle < 112.5f)
                AiRoam_TurnIn(m, frame, &toCentre, angle);
        } else if (!(len < (long double)m->area->radius + 1.0f)) {
            m->turning = 0;
            m->turned = 0;
        }
    } else {
        AiRoam_RandomTurn(m, frame, dt);
    }
    AiRoam_Move(ai, m, body, dt);
}
RE_HOOK(0x00447510, AiMove_UpdateRoam);

u8 __fastcall AiMove_StartRoamBox(AiRec* ai, AiRoamArea* area, f32 speed, f32 turnRate)
{
    ai->moveMode = AIMOVE_ROAM_BOX;
    AiRoam_Init(ai, area, speed, turnRate);
    return 1;
}
RE_HOOK(0x004479E0, AiMove_StartRoamBox);

u8 __fastcall AiMove_SetRoamBoxTurns(AiRec* ai, u32 unused, f32 period, f32 periodVar, f32 angle, f32 angleVar,
                                     f32 rate)
{
    (void)unused;
    if (ai->moveMode != AIMOVE_ROAM_BOX)
        return 0;
    AiRoam_SetTurns(ai, period, periodVar, angle, angleVar, rate);
    return 1;
}
RE_HOOK(0x00447A70, AiMove_SetRoamBoxTurns);

void __thiscall AiMove_UpdateRoamBox(AiRec* ai, f32 dt)
{
    AiRoamState* m = ROAM(ai);
    ObjBody* body = (ObjBody*)Obj_GetFrame(ai->objId);
    ObjFrame* frame = &body->frame;
    const AiRoamArea* area = m->area;
    // where it is heading inside the box, and the direction to the box's middle
    f32 px = hal_Rounded((long double)frame->pos.x + body->vel.x - area->pos.x);
    f32 pz = hal_Rounded((long double)body->vel.z + frame->pos.z - area->pos.z);
    HalVec3 toCentre;
    toCentre.x = hal_Rounded(frame->pos.x - ((long double)area->size.x * 0.5f + area->pos.x));
    toCentre.y = hal_Rounded(frame->pos.y - ((long double)area->size.y * 0.5f + area->pos.y));
    toCentre.z = hal_Rounded(frame->pos.z - ((long double)area->size.z * 0.5f + area->pos.z));
    (void)hal_VecNormalize(&toCentre);
    s32 out = 0;
    if (px < 0.0f)
        out = 1;
    else if (px > m->area->size.x)
        out = 2;
    if (pz < 0.0f)
        out |= 4;
    else if (pz > m->area->size.z)
        out |= 8;
    if (out != 0) {
        // the side's inward axis
        HalVec3 in = { 0.0f, 0.0f, 0.0f };
        switch (out) {
        case 1: in.x = 1.0f; break;
        case 2: in.x = -1.0f; break;
        case 4: in.z = 1.0f; break;
        case 5: in.x = 0.70710677f; in.z = 0.70710677f; break;
        case 6: in.x = -0.70710677f; in.z = 0.70710677f; break;
        case 8: in.z = -1.0f; break;
        case 9: in.x = 0.70710677f; in.z = -0.70710677f; break;
        case 10: in.x = -0.70710677f; in.z = -0.70710677f; break;
        }
        // Quirk: the angle and the turn inwards use the direction to the middle, the turn back the side's axis.
        f32 angle = hal_Rounded((long double)Math_Acos(hal_Rounded(hal_VecDot(&toCentre, &frame->fwd))) * 57.29578f);
        if (!m->turning) {
            if (!m->turned)
                AiRoam_TurnBack(m, frame, &in);
            else if (angle < 112.5f)
                AiRoam_TurnIn(m, frame, &toCentre, angle);
        } else if (px < -1.0f || px > (long double)m->area->size.x + 1.0f || pz < -1.0f
                   || pz > (long double)m->area->size.z + 1.0f) {
            AiRoam_TurnIn(m, frame, &toCentre, angle);
        }
    } else {
        AiRoam_RandomTurn(m, frame, dt);
    }
    AiRoam_Move(ai, m, body, dt);
}
RE_HOOK(0x00447AC0, AiMove_UpdateRoamBox);
