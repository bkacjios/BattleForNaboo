// The life of a player craft: setting up its model, putting it in the level, damage, death and coming back.
// The craft record is a CraftVars; its craft object has variables of its own (CraftObj).
#include "re/hook.h"
#include "hal/hal.h"
#include "gsys/gsys.h"
#include "main/object.h"
#include "main/model.h"
#include "main/room.h"
#include "main/frame.h"
#include "main/score.h"
#include "main/shadows.h"
#include "gsys/input.h"
#include "musyx/lib.h"
#include "world/l3d.h"
#include "craft/players.h"
#include "craft/craft_local.h"
#include "ai/ai.h"
#include "craft/secondary.h"
#include "camera/camera.h"
#include "camera/camera_update.h"
#include "weapons/shot.h"
#include "world/level_params.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_InCutscene     RE_GLOBAL(0x005430FC, u8)
#define g_StartDelay     RE_GLOBAL(0x00542D50, f32)
#define g_Unk_543074     RE_GLOBAL(0x00543074, u32)    // cheats
#define g_CheatBits      RE_GLOBAL(0x00543082, u32)    // and more of them
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)    // LOOP_*
#define g_Unk_543100     RE_GLOBAL(0x00543100, f32)    // seconds since the craft appeared
#define g_Unk_54381c     RE_GLOBAL(0x0054381C, u8)
#define g_LevelData      RE_GLOBAL(0x00544914, RoomLevel* P32)
#define g_ObjLists       RE_ARRAY(0x005430A8, ObjId)
#define g_HitList        RE_GLOBAL(0x005430EC, ObjId)
#define g_Unk_54c9c0     RE_GLOBAL(0x0054C9C0, u8)     // the falling craft has exploded
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_PlayerCraft    RE_ARRAY(0x0054C700, CraftVars* P32)
#define g_PlayerObjIds   RE_ARRAY(0x0054C708, u32)
#define g_Players        RE_GLOBAL(0x0054C558, Players)
#define g_CraftModelName RE_ARRAY(0x0052B7C0, const char* P32)     // by craft type
#define g_CraftModelAlt  RE_ARRAY(0x0052B7F0, const char* P32)     // [2] with the cheat: any level, level 5

RE_FUNC(0x00424D00, u8, __cdecl, gsys_FFStub_424d00, (void));
RE_FUNC(0x00455610, void, __cdecl, Sfx_UpdateListener, (void));
RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayOnCraft, (void* owner, u32 sound));
RE_FUNC(0x00455A60, void, __fastcall, Sfx_AddEmitter, (void* emitter, void* owner, const void* pos, u32 id));
RE_FUNC(0x00487D80, x87_ret, __fastcall, Craft_GetHeight, (CraftObj* v, WorldHit* out));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_Height2, (void* out, f32 x, f32 z));
RE_FUNC(0x004AA2C0, void, __cdecl, Backdrop_Unk4AA2C0, (void));
RE_FUNC(0x004AA300, void, __cdecl, Backdrop_Unk4AA300, (void));
RE_FUNC(0x00459750, void, __fastcall, Model_SetAlpha, (void* inst, u8 alpha));
RE_FUNC(0x00497090, void, __thiscall, Players_Tint, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004D0CC0, void, __fastcall, Fx_Unk4D0CC0, (struct EngineGlow* glow, const HalVec3* velocity, f32 dt));
RE_FUNC(0x004D0910, struct EngineGlow*, __fastcall, Fx_Unk4D0910, (ModelInst* inst, u32 unused));
RE_FUNC(0x00496D90, void, __thiscall, Players_Unk496D90, (Players* p, u32 n));
RE_FUNC(0x00505601, void*, __cdecl, crt_new, (u32 size));
RE_FUNC(0x004897E0, void, __thiscall, Players_SetCamDistanceBits, (Players* p, u32 bits));
RE_FUNC(0x00489800, void, __fastcall, Players_SetCameraDistance, (Players* p));
RE_FUNC(0x004EFA30, void, __thiscall, Players_InitRumble, (Players* p, u32 n));
RE_FUNC(0x004D1680, void, __fastcall, Fx_Unk4D1680, (u8 n));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));
RE_FUNC(0x004EF9E0, void, __thiscall, Players_StopRumble, (Players* p, u32 n));

#define g_Cameras        RE_ARRAY(0x00548928, Camera)       // [player * 2 + slot]
#define g_CraftRecords   RE_ARRAY(0x0054C778, CraftVars)

void __thiscall Players_Remove(Players* p, s32 n);
CraftVars* __thiscall Players_Create(Players* p, u32 n, u32 type);
void __thiscall Players_SetUpModel(Players* p, u32 n);
void __thiscall Players_Respawn(Players* p, u32 n);
void __thiscall Players_Reset(Players* p, u32 n);
void __thiscall Players_ApplyCheats(Players* p, s32 n);
void __thiscall Players_Kill(Players* p, u32 n, u32 kind, const void* hit);
void __thiscall Players_SayRandom_48C1E0(Players* p, u32 n);
void __fastcall Craft_Explode(CraftObj* v);

static inline u32 FloatBits(f32 x)
{
    union { f32 f; u32 u; } bits = { x };
    return bits.u;
}

// Takes a node of the craft's model into `slot` and puts it back to its resting matrix.
static void Craft_TakePart(CraftObj* v, const char* name, u32 slot)
{
    ModelNode* P32 def;
    ModelInstNode* node = Model_GetNode(v->inst, name, &def);
    v->parts[slot] = node;
    v->partDefs[slot] = def;
    __builtin_memcpy(&node->node.data->local, &def->draw.local, sizeof(HalMatrix));
}

// Finds the parts of the craft's model that the guns move, and the ground below it.
void __thiscall Players_SetUpModel(Players* p, u32 n)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    if (g_LevelHasRooms) {
        HalVec3 pos;
        pos.x = (f32)((long double)v->body.frame.pos.x * 0.1f + g_LevelData->header->origin.x);
        pos.y = (f32)((long double)v->body.frame.pos.z * 0.1f + g_LevelData->header->origin.y);
        pos.z = (f32)(g_LevelData->header->origin.z - (long double)v->body.frame.pos.y * 0.1f);
        s16 room = Room_Find(&pos, 0xffff);
        v->inst->unk_0e = room;
    }
    static const char* P32 const names[4] = { "gn1", "gn2", "gn3", "gn4" };
    for (s32 i = 0; i < 4; i++) {
        s32 group;
        if (Model_CountLocators(v->inst, names[i], &group))
            v->guns[i] = (u8)group;
        else
            v->guns[i] = 0xff;
    }
    if (c->type == 2) {
        Craft_TakePart(v, "GnPrm1", 0);
        Craft_TakePart(v, "GnPrm2", 1);
        Craft_TakePart(v, "GnScdBrl", 2);
    }
    if (c->type == 8) {
        Craft_TakePart(v, "Barrel_F", 0);
        Craft_TakePart(v, "Side_Gun", 1);
        Craft_TakePart(v, "Turret", 3);
    }
    if (c->type == 5) {
        Craft_TakePart(v, "GnPrmBrl", 0);
        Craft_TakePart(v, "GnScdBrl", 2);
        Craft_TakePart(v, "GnPrmTrt", 3);
    }
    if (c->type == 3)
        Craft_TakePart(v, "Gun", 0);
    if (c->type == 9)
        Craft_TakePart(v, "guns", 0);
    WorldHit hit;
    v->floor = (f32)Craft_GetHeight(v, &hit);
    v->floorNormal = hit.normal;
}
RE_HOOK(0x0048AD50, Players_SetUpModel);

// Puts the craft into the other one that the place allows: a level of rooms or one with a ground.
void __fastcall Players_SwitchCraft(u32 n)
{
    CraftVars* c = n < 2 ? g_PlayerCraft[n] : NULL;
    CraftObj* v = c->obj;
    if (!g_LevelHasRooms && !g_HasGround)
        return;
    union { HalMatrix m; u32 frame[12]; } saved;
    __builtin_memcpy(saved.frame, v, sizeof saved.frame);
    u32 type = c->type;
    HalQuat q = v->quat;
    u32 view = v->view;
    u16 room = v->inst->unk_0e;
    Camera_StopBlend(n);
    Players_Remove(&g_Players, n);
    if (g_LevelHasRooms) {
        if (g_StartLevel == 0x12) {
            for (;;) {
                type++;
                if (type == 10) {
                    type = 11;
                    break;
                }
                if (type >= 12)
                    type = 1;
                else if (type == 6 || type == 4 || type == 11)
                    break;
            }
        } else if (type == 2) {
            type = 3;
        } else {
            type = (type != 3) + 1;
        }
    } else {
        type = c->type == 1 ? 4 : 1;      // the record has just been cleared, so 1
    }
    Players_Create(&g_Players, n, type);
    u32 id = g_PlayerObjIds[n];
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    v = c->obj;
    __builtin_memcpy(v, saved.frame, sizeof saved.frame);
    v->quat = q;
    const f32* k = &v->quat.w;
    Craft_ApplyQuat(v, &saved.m, (long double)k[2] * k[2] + (long double)k[3] * k[3] + (long double)k[0] * k[0] +
                                 (long double)k[1] * k[1]);
    v->inst->unk_0e = room;
    WorldHit hit;
    v->floor = (f32)Craft_GetHeight(v, &hit);
    v->floorNormal = hit.normal;
    v->view = view;
    Camera_EndCockpit(n);
    Camera_EndTargetView(n);
    Camera_Start(0, (u8)v->view, id);         // Quirk: always the first player, also below.
    Sfx_UpdateListener();
    Players_ApplyCheats(&g_Players, 0);
}
RE_HOOK(0x0048C990, Players_SwitchCraft);

// Puts the craft into one of another type where it is.
void __stdcall Players_ChangeCraft(u32 n, u32 type)
{
    CraftVars* c = n < 2 ? g_PlayerCraft[n] : NULL;
    CraftObj* v = c->obj;
    u8 takenOver = (c->unk_120 & 0x1000000) != 0;
    u32 saved348[12];
    __builtin_memcpy(saved348, &v->door, sizeof saved348);
    union { HalMatrix m; u32 frame[12]; WorldHit hit; } saved;
    u16 room = 0xffff;
    __builtin_memcpy(saved.frame, v, sizeof saved.frame);
    HalQuat q = v->quat;
    if (g_LevelHasRooms && v->inst)
        room = v->inst->unk_0e;
    u32 view = v->view;
    Camera_StopBlend(n);
    Players_Remove(&g_Players, n);
    Players_Create(&g_Players, n, type);
    u32 id = g_PlayerObjIds[n];
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    v = c->obj;
    if (!((g_LoopFlags & 0x2000) && g_StartLevel == 3 && c->type == 9))
        __builtin_memcpy(v, saved.frame, sizeof saved.frame);
    v->quat = q;
    Craft_ApplyQuat(v, &saved.m, Craft_QuatLengthSq(v));
    if (g_LevelHasRooms) {
        if (room != 0xffff) {
            v->inst->unk_0e = room;
        } else {
            HalVec3 pos;
            pos.x = (f32)((long double)v->body.frame.pos.x * 0.1f + g_LevelData->header->origin.x);
            pos.y = (f32)((long double)v->body.frame.pos.z * 0.1f + g_LevelData->header->origin.y);
            pos.z = (f32)(g_LevelData->header->origin.z - (long double)v->body.frame.pos.y * 0.1f);
            s16 found = Room_Find(&pos, 0xffff);
            v->inst->unk_0e = found;
        }
    }
    v->floor = (f32)Craft_GetHeight(v, &saved.hit);
    v->floorNormal = saved.hit.normal;
    v->view = view;
    Sfx_UpdateListener();
    if (takenOver) {
        c->unk_120 |= 0x1800000;
        g_Cameras[n * 2].target = id;
    } else {
        Camera_EndCockpit(n);
        Camera_EndTargetView(n);
        Camera_Start(0, (u8)v->view, id);
    }
    __builtin_memcpy(&v->door, saved348, sizeof saved348);
    Players_ApplyCheats(&g_Players, n);
}
RE_HOOK(0x0048CCF0, Players_ChangeCraft);

// Loads the craft's model and sets up the object of a new craft: shadow, sounds and lists.
void __thiscall Players_CreateObject(Players* p, u32 n, GameObj* obj)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftVars* c2 = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = c2->obj;
    s32 sound = -1;
    obj->mem = v;
    obj->frame = &v->body.frame;
    Actor_LoadCraftModel((g_Unk_543074 & 0x80000) && c->type == 2 ? g_CraftModelAlt[g_StartLevel == 5]
                                                                   : g_CraftModelName[c->type]);
    ModelInst* inst = Model_CreateInst((g_Unk_543074 & 0x80000) && c->type == 2 ? g_CraftModelAlt[g_StartLevel == 5]
                                                                                 : g_CraftModelName[c->type], NULL);
    v->inst = inst;
    obj->inst = inst;
    inst = v->inst;
    long double scale = (long double)*(f32*)&inst->def->unk_3c * 0.008f;
    v->scale = hal_Rounded(scale);
    if (c->type == 0xb)
        v->scale = hal_Rounded(scale * 0.4f);
    if (c->type == 2 && (g_Unk_543074 & 0x80000))
        v->scale = hal_Rounded((long double)v->scale * 1.2f);
    v->radius = (f32)((long double)inst->def->drawScale * v->scale);
    List_Insert(g_ObjLists[0], obj);
    List_Insert(g_HitList, obj);
    Obj_SetAiMode(obj, 0);
    v->emitterOn = 1;
    v->emitter2On = 0;
    Players_Unk496D90(p, n);
    v->glow = Fx_Unk4D0910(v->inst, 0);
    v->shadow = NULL;

    // The shadow and the engine sound, by type.
    u8 shadows = g_HasGround || g_LevelHasRooms;
    u32 kind = 0;
    f32 width = 0.0f, length = 0.0f, strength = 1.0f;
    switch (c->type) {
    case 1:  sound = 1;    kind = 4;  width = length = 2.0f; strength = 0.25f; break;
    case 2:
        if (!shadows)
            break;
        if (g_Unk_543074 & 0x80000) {
            sound = 0x22;
            Shadow* shadow = Shadow_Create(2, 0x3fcccccd, 0x40333333);      // 1.6 by 2.8
            v->shadow = shadow;
            shadow->alpha = 0.5f;
            shadow = v->shadow;
            if (shadow)
                shadow->sunFactor = 0.25f;
        } else {
            sound = 8;     kind = 5;  width = length = 2.2f; strength = 0.25f;
        }
        break;
    case 3:  sound = 7;    kind = 10; width = length = 1.7f; strength = 0.25f; break;
    case 4:  sound = 0x1c; kind = 0;  width = length = 2.8f; break;
    case 5:
        sound = 9;
        if (shadows)
            v->shadow = NULL;
        break;
    case 6:  sound = 0x20; kind = 9;  width = length = 4.0f; break;
    case 7:  sound = 0x1b; kind = 12; width = length = 4.0f; break;
    case 8:  sound = 0;    kind = 6;  width = length = 3.9f; strength = 0.25f; break;
    case 9:
        sound = 0x26;
        if (shadows)
            v->shadow = NULL;
        break;
    case 10: sound = 0x21; kind = 0;  width = length = 2.8f; break;
    case 11: sound = 0xa;  kind = 7;  width = length = 4.5f; break;
    }
    if (shadows && width != 0.0f) {
        Shadow* shadow = Shadow_Create((u8)kind, FloatBits(width), FloatBits(length));
        v->shadow = shadow;
        if (shadow)
            shadow->sunFactor = strength;
    }

    if (!(g_LoopFlags & 0x2000)) {
        Sfx_AddEmitter(&v->emitter, v, &v->body.frame.up, (u32)sound);
        u32 type = c->type;
        if (type == 5 || type == 9) {
            Sfx_AddEmitter(&v->emitter2, v, &v->body.frame.up, type == 5 ? 0x30 : 0x31);
            v->emitter2Bend = 0.0f;
            v->emitter2On = 1;
        }
    } else {
        v->emitterOn = 0;
    }
    v->engineSound = sound;
}
RE_HOOK(0x0048D120, Players_CreateObject);

// What a new craft and a restart have in common.
static void Craft_ClearObj(CraftObj* v)
{
    const HalVec3 none = { 0.0f, 0.0f, 0.0f }, down = { 0.0f, 1.0f, 0.0f }, ahead = { 0.0f, 0.0f, 1.0f };
    const HalQuat unturned = { 1.0f, 0.0f, 0.0f, 0.0f };
    v->body.frame.fwd = ahead;
    v->body.frame.up = down;
    v->body.vel = none;
    v->unk_38 = 0.0f;
    v->unk_3c = 0.0f;
    v->unk_40 = 0.0f;
    v->right = none;
    v->angles = none;
    v->turnRate = none;
    v->quat = unturned;
    v->speed = 0.0f;
    v->rawSpeed = 0.0f;
    v->floorNormal = down;
    v->floor = 0.0f;
    v->ground = 0.0f;
    v->groundNormal = down;
    v->player = 0;
    v->reload = 0.0f;
    v->unk_148 = 0;
    v->reload2 = 0.0f;
    v->levelTime = 0.0f;
    v->levelQuat = unturned;
    v->roomColor = none;
    v->bank = 0.0f;
    v->turret = 0.0f;
    v->aimPos = none;
    v->zoneNormal = none;
    v->zoneLimit = 0.0f;
    v->zoneActor = NULL;
    v->maxPitch = 0.0f;
    v->minPitch = 0.0f;
    v->fade = 1.0f;
    v->unk_344 = 0.0f;
    v->hangar = 0;
    v->grip = 1.0f;
    v->turnBackTime = 0.0f;
    v->insidePos = none;
    v->recoilTime = 0.0f;
    v->recoil = 0.0f;
    v->fallHeight = 0.0f;
    v->unk_3a4 = 0.0f;
    v->coastTime = 0.0f;
    v->straightTime = 0.0f;
    v->sinceTouch = 0.0f;
}

// A new craft of a type: clears the record and the variables of the object, picks the tuning and the handler of the
// type, puts the craft into the level and creates its object.
CraftVars* __thiscall Players_Create(Players* p, u32 n, u32 type)
{
    Players_Remove(p, n);
    CraftVars* record = &g_CraftRecords[n];
    p->craft[n] = record;
    __builtin_memset(record, 0, sizeof(CraftVars));
    CraftObj* memory = crt_new(sizeof(CraftObj));
    p->craft[n]->obj = memory;
    CraftObj* v = p->craft[n]->obj;

    Craft_ClearObj(v);
    v->inst = NULL;
    v->shadow = NULL;
    v->glow = NULL;
    v->unk_41c = 0;
    v->scale = 1.0f;
    v->radius = 1.0f;
    v->shield = 320.0f;
    v->emitterOn = 0;
    v->shots = 0;
    v->shots2 = 0;
    for (s32 i = 0; i < 4; i++) {
        v->guns[i] = 0xff;
        v->partDefs[i] = NULL;
        v->parts[i] = NULL;
    }
    v->id = 0xffff;
    v->target = 0xffff;
    v->ammo = 6;
    v->doorSide = 0;
    v->unk_37d = 0;
    v->unk_37e = 0;
    v->death = 0;
    v->recharging = 0;
    v->engineSound = -1;
    v->unk_418 = 0xffffffff;
    v->rammed = 0xffff;
    v->scenery = 0xffff;
    v->player = n;

    // The tuning function and the handler, as the jump table thunks the original stores.
    u32 tune, handler;
    switch (type) {
    case 1:  tune = RE_CODE(0x0040128F); handler = RE_CODE(0x004021DF); break;
    case 2:  tune = g_LevelHasRooms ? RE_CODE(0x00401384) : RE_CODE(0x00402298); handler = RE_CODE(0x00402991); break;
    case 3:  tune = g_LevelHasRooms ? RE_CODE(0x00402A81) : RE_CODE(0x0040284C); handler = RE_CODE(0x00402B80); break;
    case 5:  tune = RE_CODE(0x00401CD0); handler = RE_CODE(0x00402135); break;
    case 6:  tune = RE_CODE(0x00402BE4); handler = RE_CODE(0x0040152D); break;
    case 7:  tune = RE_CODE(0x00402DC4); handler = RE_CODE(0x004018CF); break;
    case 8:  tune = RE_CODE(0x00402E82); handler = RE_CODE(0x0040244B); break;
    case 9:  tune = RE_CODE(0x0040130C); handler = RE_CODE(0x00401F87); break;
    case 10: tune = RE_CODE(0x00401C8F); handler = RE_CODE(0x004016B8); break;
    case 11: tune = RE_CODE(0x004019A1); handler = RE_CODE(0x00402E28); break;
    default: tune = RE_CODE(0x00402E8C); handler = RE_CODE(0x004013FC); break;   // type 4 and anything else
    }
    p->craft[n]->tune = (void*)tune;
    Players_Respawn(p, n);
    ObjId id = Obj_Create((void*)handler, p->craft[n], 4, 0x64);
    Players_SetUpModel(p, n);
    p->objId[n] = id;
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    c->obj->id = id;
    v->view = 1;
    c = n < 2 ? p->craft[n] : NULL;
    u8 warned = (c->unk_120 & 0x40) != 0;
    v->recharging = warned;
    // Quirk: a player number above 1 reads through a null pointer.
    c = n < 2 ? p->craft[n] : NULL;
    if (c->unk_120 & 0x100)
        Players_SetCamDistanceBits(p, 0x42700000);     // 60.0f
    else
        Players_SetCameraDistance(p);
    Players_InitRumble(p, n);
    return p->craft[n];
}
RE_HOOK(0x0048A580, Players_Create);

// Draws a craft, fading with the camera's distance to it, its trail and its shadow.
void __thiscall Players_Draw(Players* p, u32 n, ModelView* view)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = c->obj;
    f32 fade = (f32)Camera_Get178(n);
    if (!(fade < 0.0f || fade > 0.0f)) {
        Model_FreeSphere(v->inst);
        return;
    }
    if (fade > 1.0f)
        fade = 1.0f;
    Model_SetAlpha(v->inst, (u8)(s32)((long double)fade * 255.0f));
    v->fade = fade;
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    if (c->unk_120 & 0x80000)
        return;
    if (g_StartLevel == 0x12) {
        c = n < 2 ? g_PlayerCraft[n] : NULL;
        if (c->unk_120 & 0x100000)
            return;
    }
    f32 radius = (f32)((long double)v->radius + v->radius);
    if (!Model_Draw(view, v->inst, NULL, radius, 3))
        return;
    Players_Tint(p, n, ((const ModelViewsMsg*)view)->seconds);
    if (v->glow)
        Fx_Unk4D0CC0(v->glow, &v->body.vel, ((const ModelViewsMsg*)view)->seconds);
    if (!v->shadow || !Camera_Unk44BED0(v->player))
        return;
    CraftVars* own = n < 2 ? p->craft[n] : NULL;
    u32 flags = own->unk_120 & 0x40000000;
    u32 room = v->inst->unk_0e;
    Shadow_Project(view, &v->body.frame, v->shadow, flags | room, flags == 0x40000000);
}
RE_HOOK(0x0048D700, Players_Draw);

// Puts the craft at a restart point, changing to the point's craft type, and keeps its shield and ammunition.
void __thiscall Players_Restart(Players* p, u32 n, const CraftPoint* point)
{
    if (point->craft)
        Players_ChangeCraft(n, point->craft);
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    u32 shield = *(u32*)&v->shield;
    u8 warned = v->recharging;
    u32 ammo = v->ammo;
    Players_Reset(p, n);
    *(u32*)&v->shield = shield;
    v->ammo = ammo;
    v->recharging = warned;
    c->unk_120 = warned ? c->unk_120 | 0x40 : c->unk_120 & ~0x40u;
    v->maxPitch = c->unk_9C;
    v->minPitch = c->unk_98;
    HalMatrix m;
    Frame_SetRotation(&v->body.frame, point->euler.x, point->euler.y, point->euler.z);
    Frame_ToMatrix(&m, &v->body.frame, 1.0f);
    v->body.frame.pos = point->pos;
    HalVec3* fwd = &v->body.frame.fwd;
    HalVec3* up = &v->body.frame.up;
    fwd->x = m.m[2];
    fwd->y = m.m[5];
    fwd->z = m.m[8];
    hal_VecNormalize(fwd);
    up->x = m.m[1];
    up->y = m.m[4];
    up->z = m.m[7];
    hal_VecNormalize(up);
    hal_QuatFromMtx(&m, &v->quat);
    union { HalMatrix m; WorldHit hit; } work;
    Craft_ApplyQuat(v, &work.m, Craft_QuatLengthSq(v));
    Hud_Reset();
    v->floor = (f32)Craft_GetHeight(v, &work.hit);
    v->floorNormal = work.hit.normal;
    Secondary_StopAll();
    Secondary_InitFromConfig(0, 0);
    Sfx_UpdateListener();
    Fx_Unk4D1680(0);
}
RE_HOOK(0x0048D9C0, Players_Restart);

// Where a gun of the craft is, with the craft's velocity. 0xff: the craft itself.
void __fastcall Craft_GetGunFrame(CraftVars* c, u32 gun, ObjBody* out)
{
    CraftObj* v = c->obj;
    s32 locator = gun == 0xff ? 0xff : v->guns[gun];
    if (locator == 0xff) {
        __builtin_memcpy(out, &v->body, sizeof(ObjBody));
    } else {
        Model_GetLocatorFrameEx(v->inst, NULL, 0, &locator, (ObjFrame*)out, NULL, 0);
        out->vel = v->body.vel;
    }
    if (c->unk_120 & 0x2000) {
        HalMatrix m;
        HalVec3 pos, angles;
        Frame_ToMatrix(&m, &out->frame, 1.0f);
        Mtx_ToEuler(&m, &pos, &angles);
        Mtx_FromEuler(&m, angles.x, -v->bank, angles.z);
        Frame_FromMatrix(&out->frame, &m);
        Frame_Orthonormalize(&out->frame);
    }
}
RE_HOOK(0x0048DEB0, Craft_GetGunFrame);

// Where the secondary weapon fires from.
void __fastcall Craft_GetSecondaryFrame(CraftVars* c, ObjBody* out)
{
    u32 type = c->type;
    if (type != 2 && type != 8 && type != 5 && type != 3 && type != 9) {
        __builtin_memcpy(out, &c->obj->body, sizeof(ObjBody));
        return;
    }
    u32 gun;
    if (type != 8 && (type != 5 || Secondary_IsBusy(0)) && c->type != 3)
        gun = 2;
    else
        gun = c->type == 5 ? 3 : 0;
    Craft_GetGunFrame(c, gun, out);
    if (c->type != 8 && c->type != 5)
        out->frame.pos = c->obj->body.frame.pos;
}
RE_HOOK(0x0048DFF0, Craft_GetSecondaryFrame);

// The upgrades a craft has, from the bonus cheats: one bit each in Players.unk_13c, with a factor in unk_140.
void __thiscall Players_ApplyUpgrades(Players* p, u32 n)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = c->obj;
    f32* row = p->unk_140[n];
    u8 bits = (u8)g_CheatBits;
    if (bits & 1) {
        row[0] = 1.3f;
        p->unk_13c |= 1;
    }
    switch (c->unk_110) {
    case 2:
        if ((g_CheatBits & 4) || (g_Unk_543074 & 0x800000)) {
            row[6] = 1.0f;
            p->unk_13c |= 0x40;
            c->unk_110 = 3;
        } else if ((g_CheatBits & 2) || (g_Unk_543074 & 0x2000000)) {
            row[2] = 1.0f;
            p->unk_13c |= 4;
        }
        break;
    case 5:
        if ((g_CheatBits & 0x20) || (g_Unk_543074 & 0x1000000)) {
            row[8] = 1.0f;
            p->unk_13c |= 0x100;
            c->unk_110 = 9;
        } else if ((g_CheatBits & 0x10) || (g_Unk_543074 & 0x800000)) {
            row[7] = 1.0f;
            p->unk_13c |= 0x80;
            c->unk_110 = 8;
        } else if ((g_CheatBits & 8) || (g_Unk_543074 & 0x2000000)) {
            row[3] = 1.0f;
            p->unk_13c |= 8;
        }
        break;
    case 4:
    case 10:
        if ((g_CheatBits & 0x40) || (g_Unk_543074 & 0x200000)) {
            row[4] = 1.0f;
            p->unk_13c |= 0x10;
        }
        break;
    }
    if ((g_CheatBits & 0x80) || (g_Unk_543074 & 0x80000000)) {
        row[1] = 1.0f;
        p->unk_13c |= 2;
        long double shield = (long double)c->unk_EC * 1.1f;
        c->unk_EC = (f32)shield;
        v->shield = (f32)shield;
    }
    if ((g_CheatBits & 0x100) || (g_Unk_543074 & 0x100000)) {
        row[9] = 0.85f;
        p->unk_13c |= 0x200;
    }
    if (g_Unk_543074 & 0x8000) {
        c->unk_E8 <<= 1;
        v->ammo = c->unk_E8;
    }
}
RE_HOOK(0x0048B200, Players_ApplyUpgrades);

// Takes a craft out of play: its force feedback, sounds and place in the object lists.
void __thiscall Players_Suspend(Players* p, u32 n)
{
    if (n >= 2 || !p->craft[n])
        return;
    CraftObj* v = p->craft[n]->obj;
    Players_StopRumble(p, 0);
    gsys_FFStopAll(0);
    if (v->emitterOn) {
        sndRemoveEmitter(&v->emitter);
        v->emitterOn = 0;
    }
    if (v->emitter2On) {
        sndRemoveEmitter(&v->emitter2);
        v->emitter2On = 0;
    }
    Secondary_StopAll();
    GameObj* obj = Obj_Get(v->id);
    List_Remove(g_ObjLists[0], obj);
    List_Remove(g_HitList, obj);
}
RE_HOOK(0x0048B4F0, Players_Suspend);

// Puts it back.
void __thiscall Players_Resume(Players* p, u32 n)
{
    if (n >= 2 || !p->craft[n])
        return;
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    if (!v->emitterOn && v->engineSound != -1) {
        Sfx_AddEmitter(&v->emitter, v, &v->body.frame.up, v->engineSound);
        v->emitterOn = 1;
    }
    if (!v->emitter2On && (c->type == 5 || c->type == 9)) {
        Sfx_AddEmitter(&v->emitter2, v, &v->body.frame.up, c->type == 5 ? 0x30 : 0x31);
        v->emitter2Bend = 0.0f;
        v->emitter2On = 1;
    }
    gsys_FFStub_424d00();
    GameObj* obj = Obj_Get(v->id);
    List_Insert(g_ObjLists[0], obj);
    List_Insert(g_HitList, obj);
    if (v->inst)
        Fx_Unk4D1680(0);
    v->speed = c->unk_70;
    f32 speed = v->speed;
    HalVec3 dir = v->body.frame.fwd;
    v->body.vel.x = (f32)((long double)speed * dir.x);
    v->body.vel.y = (f32)((long double)speed * dir.y);
    v->body.vel.z = (f32)((long double)speed * dir.z);
}
RE_HOOK(0x0048B5B0, Players_Resume);

// The variables of a craft as it first appears.
void __thiscall Players_Reset(Players* p, u32 n)
{
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    ControlParams* control = &p->control[n];
    ControlParams_SetCraft(control);
    if (c->tune)
        ((void (__fastcall*)(CraftVars*))c->tune)(c);
    RE_ARRAY(0x0054CA38, u32)[n] = 0;
    ControlParams_InitForCraft(control, 0);
    if (c->unk_120 & 8)
        control->unk_48 = 0;
    if (c->type == 1)
        control->unk_74 = 0.15f;

    Craft_ClearObj(v);
    v->shield = 320.0f;
    v->shots = 0;
    v->shots2 = 0;
    v->target = 0xffff;
    v->ammo = 6;
    v->doorSide = 0;
    v->death = 0;
    v->recharging = 0;
    v->rammed = 0xffff;
    v->scenery = 0xffff;

    v->shield = c->unk_EC;
    v->ammo = c->unk_E8;
    Players_ApplyUpgrades(p, n);
    Sfx_UpdateListener();
}
RE_HOOK(0x0048B710, Players_Reset);

// Puts the craft at the start of the level, or where it was saved, and starts everything that goes with it.
void __thiscall Players_Respawn(Players* p, u32 n)
{
    Players_Reset(p, n);
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    v->maxPitch = c->unk_9C;
    v->minPitch = c->unk_98;

    HalMatrix m;
    const CraftPoint* start = NULL;
    if (p->saved[n] == NULL) {
        start = (const CraftPoint*)L3d_FindByName("player_StartPosition");
        if (start) {
            v->body.frame.pos = start->pos;
            Frame_SetRotation(&v->body.frame, start->euler.x, start->euler.y, start->euler.z);
            Frame_ToMatrix(&m, &v->body.frame, 1.0f);
            p->unk_134 = start->unk_64;
            p->unk_138 = start->unk_68;
        }
    }
    if (!start) {
        const CraftPoint* saved = p->saved[n];
        if (saved) {
            v->body.frame.pos = saved->pos;
            saved = p->saved[n];
            Frame_SetRotation(&v->body.frame, saved->euler.x, saved->euler.y, saved->euler.z);
        } else {
            v->body.frame.pos.x = 0.0f;
            v->body.frame.pos.y = -10.0f;
            v->body.frame.pos.z = 0.0f;
            v->body.frame.fwd.x = 0.0f;
            v->body.frame.fwd.y = 0.0f;
            v->body.frame.fwd.z = 1.0f;
            v->body.frame.up.x = 0.0f;
            v->body.frame.up.y = 1.0f;
            v->body.frame.up.z = 0.0f;
            p->unk_134 = -255.0f;
            p->unk_138 = 99999.0f;
        }
        Frame_ToMatrix(&m, &v->body.frame, 1.0f);
    }

    if (g_HasGround && (c->unk_120 & 8)) {
        long double h;
        if (c->unk_120 & 0x100)
            h = Terrain_Height2(NULL, v->body.frame.pos.x, v->body.frame.pos.z);
        else
            h = Ground_Height(&v->body.frame.pos, 0xffff, NULL);
        v->body.frame.pos.y = (f32)(h - ((long double)c->unk_F4 + 1.0f));
    }
    hal_QuatFromMtx(&m, &v->quat);
    Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));

    if (v->inst) {
        Players_SetUpModel(p, n);
        Hud_Reset();
        WorldHit hit;
        v->floor = (f32)Craft_GetHeight(v, &hit);
        v->floorNormal = hit.normal;
        Fx_Unk4D1680(0);
    }
    if (!g_LevelHasRooms)
        v->unk_3a4 = 5.0f;
    else
        v->unk_3a4 = 0.0f;
    g_Unk_543100 = 0.0f;
    Camera_EndCockpit(n);
    Camera_EndTargetView(n);
    Secondary_InitFromConfig(0, 0);
    Callouts_Init(&p->callouts);
    p->callouts.timer = 0.0f;
    p->callouts.last = 0xffffffff;
    Sfx_UpdateListener();
    for (s32 i = 0; i < 5; i++)
        __builtin_memset(&v->knocks[i], 0, offsetof(CraftKnock, once));
    Players_ApplyCheats(p, n);
}
RE_HOOK(0x0048BA20, Players_Respawn);

// A hit on a player craft: the shield goes down, and at nothing it dies.
void __thiscall Players_Damage(Players* p, u32 n, DamageMsg* msg)
{
    if (!(g_Unk_543100 > 2.5f) || GameLoop_IsEnding())
        return;
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftVars* c2 = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = c2->obj;
    if ((g_LoopFlags & 0x4000) || g_InCutscene)
        return;
    if (c->unk_120 & (0x800000 | 0x100000 | 0x80000))
        return;
    if (!(v->shield >= 0.0f)) {
        Players_Kill(p, 0, 0, NULL);        // Quirk: always the first player.
        return;
    }
    v->shield = (f32)(v->shield - (long double)(s32)msg->damage);
    const ShotHit* hit = msg->hit;
    if (hit && msg->kind >= 0xe && !(v->speed < c->unk_78)) {
        if (hit->kind == 2) {
            msg->sound = 0x63;
            Players_Rumble(p, n, 7);
        } else if (hit->kind == 4) {
            Players_Rumble(p, n, 7);
            msg->sound = 0x63;
        }
    }
    if (msg->damage == 0)
        return;
    if (msg->kind < 0xe) {
        msg->sound = 0x67;
        Players_Rumble(p, n, msg->kind == 6 ? 7 : 0);
    }
    if (msg->kind == 0x11)
        msg->sound = 0x64;
    else if (msg->kind == 0xf)
        msg->sound = 0x62;

    if (!(v->shield > 0.0f)) {
        hit = msg->hit;
        if (hit) {
            if ((c->unk_120 & 4) && hit->kind == 2) {
                Players_Kill(p, n, 2, hit);
                return;
            }
            if (g_HasGround && (c->unk_120 & 8) && hit->kind == 3) {
                Players_Kill(p, n, 3, hit);
                return;
            }
        }
        if ((long double)v->floor - v->body.frame.pos.y > c->unk_FC)
            Players_Kill(p, n, 1, hit);
        else
            Players_Kill(p, n, 0, NULL);
        return;
    }
    if (v->recharging) {
        long double left = (long double)v->shield / c->unk_EC;
        if (!(left >= 0.25f)) {
            Callouts_SayOnce(&p->callouts, 0x34a, 0);
            Callouts_SayOnce(&p->callouts, 0x1cb, 1);
            v->recharging = 0;
            c->unk_120 &= ~0x40u;
        } else if (!(left >= 0.5f)) {
            Callouts_SayOnce(&p->callouts, 0x1ca, 1);
        }
    }
}
RE_HOOK(0x0048BE50, Players_Damage);

// The craft dies. kind: 0 at once, 1 it falls first, 2 against scenery, 3 on the ground.
void __thiscall Players_Kill(Players* p, u32 n, u32 kind, const void* hit)
{
    Backdrop_Unk4AA2C0();
    Backdrop_Unk4AA300();
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    v->death = (u8)kind;
    c->unk_120 |= 0x100000;
    g_Unk_54c9c0 = 0;
    if (kind == 0 || kind == 2) {
        c->unk_120 |= 0x80000;
        ShadowObj_CreateFading(3, v->body.frame.pos.x, v->body.frame.pos.z, 0x40800000, 0x40800000, 0.2f);
    }
    Craft_Explode(v);
    c->unk_10C = 3.0f;
    if (!g_LevelHasRooms) {
        Camera_StartWatch(n, v->id, kind, hit);
    } else {
        v->body.vel.x = v->body.vel.y = v->body.vel.z = 0.0f;
        v->turnRate.x = v->turnRate.y = v->turnRate.z = 0.0f;
    }
    if (kind == 3)
        v->body.vel.x = v->body.vel.y = v->body.vel.z = 0.0f;
    Players_SayRandom_48C1E0(p, n);
    Secondary_StopAll();
}
RE_HOOK(0x0048C2B0, Players_Kill);

// What a dead craft does: falls, explodes, and in the end comes back if there are lives left.
void __thiscall Players_UpdateDead(Players* p, u32 n, f32 dt)
{
    if (p->unk_1b8[n] == 0)
        return;
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    long double t = (long double)c->unk_10C - dt;
    c->unk_10C = (f32)t;
    if (!(t > 0.0f)) {
        if (!(g_Unk_543074 & 0x4000))
            p->unk_1b8[n]--;
        g_Unk_54381c--;
        if (p->unk_1b8[n] == 0) {
            GameLoop_RequestEnd(0);
            return;
        }
        Players_Respawn(p, n);
        if (!g_LevelHasRooms)
            Camera_EndWatch(n);
        Camera_Start(n, (u8)v->view, v->id);
        g_StartDelay = 1.0f;
        Callouts_Init(&p->callouts);
        v->recharging = (c->unk_120 & 0x40) != 0;
        return;
    }
    if (g_LevelHasRooms) {
        if (!(c->unk_120 & 0x80000)) {
            c->unk_10C = 2.0f;
            c->unk_120 |= 0x80000;
        }
    } else if (v->death == 1 && !(c->unk_120 & 0x80000)) {
        Players_Rumble(p, n, 0xb);
        if (!((long double)Ground_Height(&v->body.frame.pos, 0xffff, NULL) - v->body.frame.pos.y >= 2.0f)) {
            c->unk_10C = 2.0f;
            v->body.vel.x = v->body.vel.y = v->body.vel.z = 0.0f;
            c->unk_120 |= 0x80000;
            WorldHit hit;
            v->body.frame.pos.y = (f32)Ground_Height(&v->body.frame.pos, v->inst->unk_0e, &hit);
            if (hit.unk_00 == 3) {
                Sfx_PlayOnCraft(v, 0x64);
            } else {
                Sfx_PlayOnCraft(v, 0x62);
                if (!g_Unk_54c9c0)
                    ShadowObj_CreateFading(3, v->body.frame.pos.x, v->body.frame.pos.z, 0x40800000, 0x40800000, 0.2f);
            }
        } else {
            HalQuat spin, turned;
            c->unk_10C = 10.0f;
            v->body.vel.y = (f32)((long double)dt * 100.0f + v->body.vel.y);
            v->body.frame.pos.x = (f32)((long double)dt * v->body.vel.x + v->body.frame.pos.x);
            v->body.frame.pos.y = (f32)((long double)dt * v->body.vel.y + v->body.frame.pos.y);
            v->body.frame.pos.z = (f32)((long double)dt * v->body.vel.z + v->body.frame.pos.z);
            hal_QuatFromAxisIndex(&spin, 2, (f32)((long double)dt * 90.0f));
            hal_QuatMul(&v->quat, &spin, &turned);
            v->quat = turned;
            HalMatrix m;
            Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));
        }
    }
    if ((c->unk_120 & 0x80000) && !g_Unk_54c9c0) {
        Craft_Explode(v);
        g_Unk_54c9c0 = 1;
        Players_Rumble(p, n, 0xc);
    }
}
RE_HOOK(0x0048C4C0, Players_UpdateDead);
