// The level script commands of 0x4400F0-0x441730.
#include <string.h>
#include "ai/ai_local.h"
#include "ai/bdroid.h"
#include "ai/ai_move.h"
#include "ai/ai_script.h"
#include "main/gameloop.h"
#include "main/radar.h"
#include "main/fx_misc.h"

#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_Time              RE_GLOBAL(0x00543040, f32)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_ScriptRadius      RE_GLOBAL(0x00548550, f32)         // of the commands naming an actor, 0: its group
#define g_StatsByte15       RE_GLOBAL(0x0054381D, u8)
#define g_ObjectiveNew        RE_GLOBAL(0x005438C9, u8)
#define g_ObjectiveHidden        RE_GLOBAL(0x005438CA, u8)
#define g_GroundShiftEnd        RE_GLOBAL(0x00549E3C, f32)         // the time the vector below is for
#define g_GroundShift        RE_ARRAY(0x00549E50, u32)          // [3]
#define g_GroundShifts        RE_GLOBAL(0x00549E7C, u8)
#define g_GroundShiftTo         RE_ARRAY(0x00549E88, u32)          // [3]
#define g_GroundShiftFrom      RE_ARRAY(0x00549EA0, u32)          // [3]
#define g_GroundShiftStart     RE_GLOBAL(0x00549F00, f32)
#define g_BorderFromTime    RE_GLOBAL(0x00543B74, f32)
#define g_BorderFrom        RE_ARRAY(0x00543B84, u8)           // [3]
#define g_BorderTo          RE_ARRAY(0x00543848, u8)           // [3]
#define g_BorderToTime      RE_GLOBAL(0x0054384C, f32)
#define g_BorderTime0       RE_GLOBAL(0x00555ED8, f32)
#define g_BorderTime1       RE_GLOBAL(0x00555EE0, f32)
#define g_DrawBorder0       RE_GLOBAL(0x0054382E, u8)
#define g_DrawBorder1       RE_GLOBAL(0x0054382C, u8)
#define g_Unk_55B654        RE_GLOBAL(0x0055B654, u8)
#define g_NoSky             RE_GLOBAL(0x0054384B, u8)
#define g_Unk_54A1A0        RE_GLOBAL(0x0054A1A0, u8)

RE_FUNC(0x0045A270, void, __fastcall, Obstacle_Damage, (u32 id, DamageMsg* msg));
RE_FUNC(0x00478010, void, __fastcall, Unk_478010, (const u8* cmd));
RE_FUNC(0x004E7C30, void, __fastcall, Cutscene_Start, (u32 number));
RE_FUNC(0x004E7C00, void, __thiscall, Cutscene_StartDelayed, (u32 number, f32 delay));
RE_FUNC(0x004E6ED0, void, __thiscall, Unk_4E6ED0, (u32 id, f32 value));
RE_FUNC(0x004E6F50, void, __fastcall, Unk_4E6F50, (u32 id, u8 value));
RE_FUNC(0x004DAD10, void, __fastcall, Fx_Explosion_4DAD10, (u32 which, const HalVec3* pos));
RE_FUNC(0x004A2CF0, void, __fastcall, Fx_Explosion_4A2CF0,
        (const HalVec3* pos, u8 type, f32 size, u16 room, u32 a, u32 b));
RE_FUNC(0x0048D9C0, void, __thiscall, Unk_48D9C0, (Players* players, u32 index, LevelActor* actor));
RE_FUNC(0x00455DD0, void, __fastcall, Unk_455DD0, (u32 value));
RE_FUNC(0x00455E60, void, __cdecl, Unk_455E60, (void));

static inline u16 Cmd_U16(const u8* cmd, u32 off)
{
    u16 v;
    memcpy(&v, cmd + off, 2);
    return v;
}

static inline u32 Cmd_U32(const u8* cmd, u32 off)
{
    u32 v;
    memcpy(&v, cmd + off, 4);
    return v;
}

static inline f32 Cmd_F32(const u8* cmd, u32 off)
{
    f32 v;
    memcpy(&v, cmd + off, 4);
    return v;
}

// The record a command names by its id, else the one the script runs for.
static inline LevelActor* Script_Actor(const u8* cmd, LevelActor* actor)
{
    u16 id = Cmd_U16(cmd, 2);
    return id != 0 ? g_Level->byId[id - 1] : actor;
}

// The compass sector of the actor's object: 4 sectors for b4 < 4, else 8 (numbered from 4).
u8 __fastcall Script_If_Heading(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    actor = Script_Actor(cmd, actor);
    if (actor == NULL || actor->objId == 0xffff)
        return 0;
    const ObjFrame* frame = Obj_GetFrame(actor->objId);
    if (frame == NULL)
        return 0;
    f32 x = frame->fwd.x, z = frame->fwd.z;
    long double len;
    __asm__("fsqrt" : "=t"(len) : "0"((long double)x * x + (long double)z * z));
    long double v = z / len;
    if (x > 0.0f)
        v = 1.0f - v;
    else
        v = v + 3.0f;
    u32 sector = cmd[4];
    u32 got;
    if (sector < 4)
        got = (u32)(s32)(v + 0.5f) & 3;
    else
        got = ((u32)(s32)(v + v + 0.5f) & 7) + 4;
    return got == sector;
}
RE_HOOK(0x004400F0, Script_If_Heading);

// The actor's health in percent of its full value (Actor_GetValue) against b5: below if b4, else not below.
u8 __fastcall Script_If_Health(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    actor = Script_Actor(cmd, actor);
    if (actor == NULL)
        return 0;
    s32 full = Actor_GetValue(actor);
    if (full <= 0)
        return 0;
    s32 hp;
    if (actor->type == 3)
        hp = (s32)(g_GameConfig->obj->shield * 100.0f);
    else
        hp = (s32)((u32)actor->value * 100u);
    s32 percent = hp / full;
    if (cmd[4] != 0)
        return percent < cmd[5];
    return percent >= cmd[5];
}
RE_HOOK(0x00440200, Script_If_Health);

u8 __fastcall Script_If_Config118(const u8* cmd)
{
    u32 value = (u32)g_GameConfig->craftType;
    if (cmd[3] > 10)
        return 0;
    return value == (u32)cmd[3] + 1;
}
RE_HOOK(0x004402D0, Script_If_Config118);

// True if the actor is one of those the command names.
u8 __fastcall Script_If_InGroup(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    for (s32 i = n - 1; n > 0 && i >= 0; i--)
        if (found[i] == actor)
            return 1;
    return 0;
}
RE_HOOK(0x004403E0, Script_If_InGroup);

// The records of the reference's type within g_ScriptRadius of it (x, z); with no radius its group.
s32 __fastcall Script_CollectActors(LevelActor** out, s32 max, u32 id, LevelActor* actor)
{
    LevelActor* ref;
    if (id != 0 && (id & 0xffff) != 0xffff)
        ref = g_Level->byId[(s32)(id - 1)];
    else if (actor != NULL)
        ref = actor;
    else
        return 0;
    if (g_ScriptRadius == 0.0f)
        return Ai_CollectGroup(out, max, ref, 0);

    const ObjFrame* frame = ref->objId != 0xffff ? Obj_GetFrame(ref->objId) : NULL;
    f32 cx, cz;
    if (frame != NULL) {
        cx = frame->pos.x;
        cz = frame->pos.z;
    } else {
        cx = ref->pos.x;
        cz = ref->pos.z;
    }
    f32 radius2 = hal_Rounded((long double)g_ScriptRadius * g_ScriptRadius);
    s32 left = g_Level->numActors;
    LevelActor** next = g_Level->actors;
    s32 n = 0;
    for (; left > 0; left--, next++) {
        LevelActor* a = *next;
        if (a->type != ref->type)
            continue;
        const ObjFrame* f = a->objId != 0xffff ? Obj_GetFrame(a->objId) : NULL;
        long double dx, dz;
        if (f != NULL) {
            dx = (long double)f->pos.x - cx;
            dz = (long double)f->pos.z - cz;
        } else {
            dx = (long double)a->pos.x - cx;
            dz = (long double)a->pos.z - cz;
        }
        if (!((long double)radius2 >= dz * dz + dx * dx))
            continue;
        *out++ = a;
        if (++n >= max)
            break;
    }
    return n;
}
RE_HOOK(0x00440450, Script_CollectActors);

u8 __fastcall Script_SetMode48(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    for (s32 i = n - 1; n > 0 && i >= 0; i--) {
        LevelActor* a = found[i];
        switch (cmd[4]) {
        case 0:
        case 1:
            a->alert = 0;
            break;
        case 2:
            a->alert = 3;
            break;
        }
        if (a->type == ACTORTYPE_BDROID || a->type == ACTORTYPE_DROIDEKA)
            ((AiBdroidActor*)a)->behaviour = cmd[4];    // AiDroidekaActor has it in the same place
        if (a->objId != 0xffff)
            Ai_HandleMessage(a->objId, cmd);
    }
    return 0;
}
RE_HOOK(0x00440600, Script_SetMode48);

u8 __fastcall Script_SetRadius(const u8* cmd)
{
    u32 v = Cmd_U32(cmd, 4);
    memcpy(&g_ScriptRadius, &v, 4);
    return 0;
}
RE_HOOK(0x004406D0, Script_SetRadius);

// Damage (b6 = 0) or healing of the actors: w4 points, percent of the full value if b8; with b7 it is
// the value to end at.
u8 __fastcall Script_Damage(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    if (n <= 0)
        return 0;
    DamageMsg msg = { .sourceId = 0xffff, .ownerId = 0xffff, .kind = 6 };
    s32 amount = Cmd_U16(cmd, 4);
    // Quirk: without b8 the amount worked out for one actor is the input for the next.
    for (s32 i = n - 1; i >= 0; i--) {
        LevelActor* a = found[i];
        if (cmd[8] != 0) {
            amount = Actor_GetValue(a);
            if (amount <= 0)
                continue;
            amount = (s32)((u32)Cmd_U16(cmd, 4) * (u32)amount) / 100;
        }
        if (cmd[6] == 0) {
            if (cmd[7] != 0)
                amount = (s32)((u32)a->value - (u32)amount);
            if (amount <= 0)
                continue;
            if (a->objId != 0xffff && Obj_Get(a->objId) != NULL) {
                msg.damage = (u16)amount;
                msg_SendToList(a->objId, MSG_HIT, &msg);
            } else if ((a->flags & ACTOR_STATIC) && a->objId != 0xffff) {
                msg.damage = (u16)amount;
                Obstacle_Damage(a->objId, &msg);
            } else {
                a->value = (s32)((u32)a->value - (u32)amount);
            }
        } else {
            if (cmd[7] != 0)
                amount = (s32)((u32)amount - (u32)a->value);
            if (amount > 0)
                a->value = (s32)((u32)a->value + (u32)amount);
        }
    }
    return 0;
}
RE_HOOK(0x004406F0, Script_Damage);

// Spawner b4 - 1 of the named record, or of the script's own one if that is a spawner (type 0x1c).
u8 __fastcall Script_Spawn(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    u16 id = Cmd_U16(cmd, 2);
    if (id != 0 && id != 0xffff)
        AiSpawner_Spawn((AiSpawner*)L3d_GetById(id), cmd[4] - 1);
    else if (actor != NULL && actor->type == ACTORTYPE_SPAWNER)
        AiSpawner_Spawn((AiSpawner*)actor, cmd[4] - 1);
    return 0;
}
RE_HOOK(0x004408A0, Script_Spawn);

// The commands below hand the whole record to the objects (Ai_HandleMessage). The same code six times.
u8 __fastcall Script_SetTarget(const u8* cmd, const void* a, LevelActor* actor)
{
    return Script_SendToObjects(cmd, Cmd_U16(cmd, 2), a, actor);
}
RE_HOOK(0x00440920, Script_SetTarget);

u8 __fastcall Script_SendToObjects(const u8* cmd, u16 id, const void* unused, LevelActor* actor)
{
    (void)unused;
    ObjId found[20];
    s32 n = Script_CollectObjects(found, 20, id, actor);
    for (s32 i = n - 1; n > 0 && i >= 0; i--)
        Ai_HandleMessage(found[i], cmd);
    return 0;
}
RE_HOOK(0x00440950, Script_SendToObjects);

// As Script_CollectActors, the object ids of those that have an object.
s32 __fastcall Script_CollectObjects(ObjId* out, s32 max, u32 id, LevelActor* actor)
{
    LevelActor* ref;
    if (id != 0 && (id & 0xffff) != 0xffff)
        ref = g_Level->byId[(s32)(id - 1)];
    else if (actor != NULL)
        ref = actor;
    else
        return 0;
    if (g_ScriptRadius == 0.0f)
        return Actor_CollectObjects(out, max, ref, 0);

    const ObjFrame* frame = ref->objId != 0xffff ? Obj_GetFrame(ref->objId) : NULL;
    f32 cx, cz;
    if (frame != NULL) {
        cx = frame->pos.x;
        cz = frame->pos.z;
    } else {
        cx = ref->pos.x;
        cz = ref->pos.z;
    }
    f32 radius2 = hal_Rounded((long double)g_ScriptRadius * g_ScriptRadius);
    s32 left = g_Level->numActors;
    LevelActor** next = g_Level->actors;
    s32 n = 0;
    for (; left > 0; left--, next++) {
        LevelActor* a = *next;
        if (a->type != ref->type || a->objId == 0xffff)
            continue;
        const ObjFrame* f = Obj_GetFrame(a->objId);
        if (f == NULL)
            continue;
        long double dx = (long double)f->pos.x - cx;
        long double dz = (long double)f->pos.z - cz;
        if (!((long double)radius2 >= dz * dz + dx * dx))
            continue;
        *out++ = a->objId;
        if (++n >= max)
            break;
    }
    return n;
}
RE_HOOK(0x004409C0, Script_CollectObjects);

// Level 16 with a record of type 0x29 first: every record of types 0x29-0x2b instead of the named ones.
u8 __fastcall Script_Despawn(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    if (n <= 0)
        return 0;
    if (g_StartLevel == 0x10 && found[0]->type == ACTORTYPE_SCENERY) {
        s32 left = g_Level->numById;
        LevelActor** next = g_Level->byId;
        for (; left > 0; left--, next++)
            if ((*next)->type == ACTORTYPE_SCENERY || (*next)->type == ACTORTYPE_CORE_PART ||
                (*next)->type == ACTORTYPE_GUN_2B)
                Actor_Despawn(*next);
        return 0;
    }
    for (s32 i = n - 1; i >= 0; i--)
        Actor_Despawn(found[i]);
    return 0;
}
RE_HOOK(0x00440B70, Script_Despawn);

u8 __fastcall Script_Requeue(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    if (n <= 0)
        return 0;
    if (g_StartLevel == 0x10 && found[0]->type == ACTORTYPE_SCENERY) {
        s32 left = g_Level->numById;
        LevelActor** next = g_Level->byId;
        for (; left > 0; left--, next++)
            if ((*next)->type == ACTORTYPE_SCENERY || (*next)->type == ACTORTYPE_CORE_PART ||
                (*next)->type == ACTORTYPE_GUN_2B)
                Actor_Requeue(*next);
        return 0;
    }
    for (s32 i = n - 1; i >= 0; i--)
        Actor_Requeue(found[i]);
    return 0;
}
RE_HOOK(0x00440C40, Script_Requeue);

u8 __fastcall Script_SetSide(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    for (s32 i = n - 1; n > 0 && i >= 0; i--) {
        LevelActor* a = found[i];
        ActorCondition* cond = Actor_GetCondition(a);
        if (cond == NULL)
            continue;
        cond->side = cmd[4];
        if (a->objId != 0xffff && Obj_Get(a->objId) != NULL)
            Ai_HandleMessage(a->objId, cmd);
    }
    return 0;
}
RE_HOOK(0x00440D10, Script_SetSide);

u8 __fastcall Script_SetAlert(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    for (s32 i = n - 1; n > 0 && i >= 0; i--) {
        LevelActor* a = found[i];
        a->alert = cmd[4];
        if (a->objId != 0xffff && Obj_Get(a->objId) != NULL)
            Ai_HandleMessage(a->objId, cmd);
    }
    return 0;
}
RE_HOOK(0x00440DB0, Script_SetAlert);

u8 __fastcall Script_Fire(const u8* cmd, const void* a, LevelActor* actor)
{
    return Script_SendToObjects(cmd, Cmd_U16(cmd, 2), a, actor);
}
RE_HOOK(0x00440E40, Script_Fire);

u8 __fastcall Script_DroidekaShots(const u8* cmd, const void* a, LevelActor* actor)
{
    return Script_SendToObjects(cmd, Cmd_U16(cmd, 2), a, actor);
}
RE_HOOK(0x00440E70, Script_DroidekaShots);

u8 __fastcall Script_SetSpeed(const u8* cmd, const void* a, LevelActor* actor)
{
    return Script_SendToObjects(cmd, Cmd_U16(cmd, 2), a, actor);
}
RE_HOOK(0x00440EA0, Script_SetSpeed);

u8 __fastcall Script_SetHeight(const u8* cmd, const void* a, LevelActor* actor)
{
    return Script_SendToObjects(cmd, Cmd_U16(cmd, 2), a, actor);
}
RE_HOOK(0x00440ED0, Script_SetHeight);

u8 __fastcall Script_SetNextPath(const u8* cmd, const void* a, LevelActor* actor)
{
    return Script_SendToObjects(cmd, Cmd_U16(cmd, 2), a, actor);
}
RE_HOOK(0x00440F00, Script_SetNextPath);

u8 __fastcall Script_EndLevel(const u8* cmd)
{
    if (!(g_LoopFlags & 0x8000))
        GameLoop_RequestEnd(cmd[3] == 0);
    return 0;
}
RE_HOOK(0x00440F30, Script_EndLevel);

u8 __fastcall Script_SetStats15(const u8* cmd)
{
    if (!(g_LoopFlags & 0x8000))
        g_StatsByte15 = cmd[3];
    return 0;
}
RE_HOOK(0x00440F60, Script_SetStats15);

u8 __fastcall Script_RadarAlert(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    for (s32 i = n - 1; n > 0 && i >= 0; i--)
        Radar_Alert(found[i]);
    return 0;
}
RE_HOOK(0x00440F90, Script_RadarAlert);

u8 __fastcall Script_SetActorFlag1000(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    LevelActor* found[20];
    s32 n = Script_CollectActors(found, 20, Cmd_U16(cmd, 2), actor);
    for (s32 i = n - 1; n > 0 && i >= 0; i--)
        found[i]->flags |= 0x1000;
    return 0;
}
RE_HOOK(0x00441000, Script_SetActorFlag1000);

u8 __fastcall Script_If_Random(const u8* cmd)
{
    return (s32)(Random_Float() * 100.0f) < cmd[3];
}
RE_HOOK(0x00441070, Script_If_Random);

u8 __fastcall Script_SetFog(const u8* cmd)
{
    Unk_478010(cmd);
    return 0;
}
RE_HOOK(0x004410B0, Script_SetFog);

u8 __fastcall Script_Cutscene(const u8* cmd)
{
    if (!(g_LoopFlags & 0x18000))
        Cutscene_Start((u32)cmd[3] - 1);
    return 0;
}
RE_HOOK(0x004410D0, Script_Cutscene);

u8 __fastcall Script_CutsceneDelayed(const u8* cmd)
{
    if (!(g_LoopFlags & 0x18000))
        Cutscene_StartDelayed((u32)cmd[3] - 1, Cmd_F32(cmd, 4));
    return 0;
}
RE_HOOK(0x00441100, Script_CutsceneDelayed);

u8 __fastcall Script_SetPathPos(const u8* cmd)
{
    Unk_4E6ED0(Cmd_U16(cmd, 2), Cmd_F32(cmd, 4));
    return 0;
}
RE_HOOK(0x00441130, Script_SetPathPos);

u8 __fastcall Script_ShowActor(const u8* cmd)
{
    Unk_4E6F50(Cmd_U16(cmd, 2), cmd[4]);
    return 0;
}
RE_HOOK(0x00441150, Script_ShowActor);

u8 __fastcall Script_SetVector(const u8* cmd)
{
    g_GroundShiftFrom[0] = g_GroundShiftTo[0];
    g_GroundShiftFrom[1] = g_GroundShiftTo[1];
    g_GroundShiftFrom[2] = g_GroundShiftTo[2];
    g_GroundShiftTo[0] = Cmd_U32(cmd, 4);
    g_GroundShiftTo[1] = Cmd_U32(cmd, 8);
    g_GroundShiftTo[2] = Cmd_U32(cmd, 0xc);
    g_GroundShiftStart = g_Time;
    g_GroundShifts = 1;
    g_GroundShiftEnd = hal_Rounded((long double)g_Time + Cmd_F32(cmd, 0x10));
    return 0;
}
RE_HOOK(0x00441170, Script_SetVector);

u8 __fastcall Script_FadeBorder(const u8* cmd)
{
    g_BorderFromTime = g_Time;
    g_BorderFrom[0] = g_BorderTo[0];
    g_BorderFrom[1] = g_BorderTo[1];
    g_BorderFrom[2] = g_BorderTo[2];
    g_BorderToTime = hal_Rounded((long double)g_Time + Cmd_F32(cmd, 4));
    g_BorderTo[0] = cmd[2];
    g_BorderTo[1] = cmd[3];
    g_BorderTo[2] = cmd[8];
    return 0;
}
RE_HOOK(0x004411F0, Script_FadeBorder);

u8 __fastcall Script_ClearVector(const u8* cmd)
{
    (void)cmd;
    g_GroundShiftTo[2] = 0;
    g_GroundShiftTo[1] = 0;
    g_GroundShiftTo[0] = 0;
    g_GroundShiftFrom[2] = 0;
    g_GroundShiftFrom[1] = 0;
    g_GroundShiftFrom[0] = 0;
    g_GroundShift[2] = 0;
    g_GroundShift[1] = 0;
    g_GroundShift[0] = 0;
    g_GroundShiftEnd = 0.0f;
    g_GroundShiftStart = 0.0f;
    g_GroundShifts = 0;
    return 0;
}
RE_HOOK(0x00441270, Script_ClearVector);

// An explosion at the point of the record; on levels without rooms its units are tenths.
u8 __fastcall Script_Explosion(const u8* cmd)
{
    HalVec3 pos;
    memcpy(&pos, cmd + 4, 12);
    f32 size = Cmd_F32(cmd, 0x10);
    if (!g_LevelHasRooms) {
        pos.x = hal_Rounded((long double)pos.x * 10.0f);
        pos.y = hal_Rounded((long double)pos.y * 10.0f);
        pos.z = hal_Rounded((long double)pos.z * 10.0f);
        size = hal_Rounded((long double)size * 10.0f);
    }
    u8 type = cmd[3];
    if (type == 3 && g_StartLevel == 0x14) {
        Fx_Explosion_4DAD10(3, &pos);
        return 0;
    }
    switch (type) {
    case 4:
        Fx_Explosion_4DAD10(0, &pos);
        break;
    case 5:
        Fx_Explosion_4DAD10(1, &pos);
        break;
    case 6:
        Fx_Explosion_4DAD10(2, &pos);
        break;
    default:
        Fx_Explosion_4A2CF0(&pos, type, size, 0, 0, 0);
        break;
    }
    return 0;
}
RE_HOOK(0x00441310, Script_Explosion);

u8 __fastcall Script_KeepBar(const u8* cmd)
{
    (void)cmd;
    g_Unk_55B654 = 1;
    return 0;
}
RE_HOOK(0x00441450, Script_KeepBar);

u8 __fastcall Script_NoSky(const u8* cmd)
{
    (void)cmd;
    g_NoSky = 1;
    return 0;
}
RE_HOOK(0x00441470, Script_NoSky);

u8 __fastcall Script_ShowBorder(const u8* cmd)
{
    switch (cmd[3]) {
    case 0:
        g_BorderTime0 = g_Time;
        g_DrawBorder0 = 1;
        g_BorderTime1 = hal_Rounded((long double)g_Time + Cmd_F32(cmd, 4));
        break;
    case 1:
        g_DrawBorder1 = 1;
        break;
    }
    return 0;
}
RE_HOOK(0x00441490, Script_ShowBorder);

u8 __fastcall Script_HideBorder(const u8* cmd)
{
    switch (cmd[3]) {
    case 0:
        g_DrawBorder0 = 0;
        break;
    case 1:
        g_DrawBorder1 = 0;
        break;
    }
    return 0;
}
RE_HOOK(0x004414E0, Script_HideBorder);

u8 __fastcall Script_RestartPlayer(const u8* cmd, const void* unused, LevelActor* actor)
{
    (void)unused;
    (void)actor;
    if (!(g_LoopFlags & 0x10000) && !(g_LoopFlags & 0x8000))
        Unk_48D9C0(&g_Players, 0, L3d_GetById(Cmd_U16(cmd, 2)));
    return 0;
}
RE_HOOK(0x00441510, Script_RestartPlayer);

// b3 = 1 turns flag 0x40 of the config's +0x120 on (and starts sound 30), else off.
u8 __fastcall Script_SetShieldRegen(const u8* cmd)
{
    if (g_GameConfig->obj->recharging == 0) {
        CraftVars* config = g_GameConfig;
        if (cmd[3] == 1) {
            config->statusFlags |= CRAFTST_RECHARGES;
            config = g_GameConfig;
            config->shieldRegen = hal_Rounded((long double)config->maxShield * 0.06f);
        } else {
            config->statusFlags &= ~(u32)CRAFTST_RECHARGES;
        }
    }
    if (cmd[3] == 1)
        Unk_455DD0(30);
    else
        Unk_455E60();
    return 0;
}
RE_HOOK(0x00441550, Script_SetShieldRegen);

u8 __fastcall Script_SetRestartPoint(const u8* cmd)
{
    g_Players.restartPoint[0] = (const CraftPoint*)L3d_GetById(Cmd_U16(cmd, 2));
    return 0;
}
RE_HOOK(0x004415E0, Script_SetRestartPoint);

u8 __fastcall Script_If_Lives(const u8* cmd)
{
    if (g_GameConfig == NULL)
        return 0;
    if (cmd[2] != 0)
        return g_PlayerLives < cmd[3];
    return g_PlayerLives >= cmd[3];
}
RE_HOOK(0x00441610, Script_If_Lives);

u8 __fastcall Script_ShowObjective(const u8* cmd)
{
    if (g_LoopFlags & 0x8000)
        return 0;
    u8 bit = (u8)(1u << (cmd[2] & 31));
    if (cmd[3] == 2)
        g_ObjectiveNew |= bit;
    else if (cmd[3] == 0)
        g_ObjectiveHidden |= bit;
    else if (cmd[3] == 1)
        g_ObjectiveHidden &= (u8)~bit;
    return 0;
}
RE_HOOK(0x00441660, Script_ShowObjective);

u8 __fastcall Script_AddToSet(const u8* cmd)
{
    if (!(g_LoopFlags & 0x10000) && !(g_LoopFlags & 0x8000))
        ActorSet_Add(L3d_GetById(Cmd_U16(cmd, 2)));
    return 0;
}
RE_HOOK(0x004416F0, Script_AddToSet);

u8 __fastcall Script_Clear_54A1A0(const u8* cmd)
{
    (void)cmd;
    if (g_StartLevel == 0x10)
        g_Unk_54A1A0 = 0;
    return 0;
}
RE_HOOK(0x00441730, Script_Clear_54A1A0);
