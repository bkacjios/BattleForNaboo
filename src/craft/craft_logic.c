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
#include "ai/craft_types.h"
#include "craft/secondary.h"
#include "camera/camera.h"
#include "camera/camera_update.h"
#include "weapons/shot.h"
#include "world/level_params.h"

#define g_LevelHasRooms  RE_GLOBAL(0x00542D35, u8)
#define g_HasGround      RE_GLOBAL(0x0054310C, u8)
#define g_InCutscene     RE_GLOBAL(0x005430FC, u8)
#define g_StartDelay     RE_GLOBAL(0x00542D50, f32)
#define g_OptionFlags     RE_GLOBAL(0x00543074, u32)    // cheats
#define g_TechItems      RE_GLOBAL(0x00543082, u32)    // and more of them
#define g_LoopFlags      RE_GLOBAL(0x00543854, u32)    // LOOP_*
#define g_CraftTime     RE_GLOBAL(0x00543100, f32)    // seconds since the craft appeared
#define g_StatsLives     RE_GLOBAL(0x0054381C, u8)
RE_VAR(0x00544914, RoomLevel*, g_LevelData);
#define g_ObjLists       RE_ARRAY(0x005430A8, ObjId)
#define g_HitList        RE_GLOBAL(0x005430EC, ObjId)
#define g_FallExploded     RE_GLOBAL(0x0054C9C0, u8)     // the falling craft has exploded
#define g_StartLevel     RE_GLOBAL(0x00542D34, u8)
#define g_CraftModelName RE_ARRAY(0x0052B7C0, u32)     // strings by craft type
#define g_CraftModelAlt  RE_ARRAY(0x0052B7F0, u32)     // [2] with the cheat: any level, level 5

RE_FUNC(0x00424D00, u8, __cdecl, gsys_FFStub_424d00, (void));
RE_FUNC(0x00455610, void, __cdecl, Sound_SnapListener, (void));
RE_FUNC(0x00455990, void, __fastcall, Sfx_PlayAt, (void* owner, u32 sound));
RE_FUNC(0x00455A60, void, __fastcall, Sfx_AddEmitter, (void* emitter, void* owner, const void* pos, u32 id));
RE_FUNC(0x00487D80, x87_ret, __fastcall, Craft_GetHeight, (CraftObj* v, CollideHit* out));
RE_FUNC(0x00473270, x87_ret, __thiscall, Terrain_SurfaceHeight, (void* out, f32 x, f32 z));
RE_FUNC(0x004AA2C0, void, __cdecl, Speech_FadeOut, (void));
RE_FUNC(0x004AA300, void, __cdecl, Speech_Enable, (void));
RE_FUNC(0x00459750, void, __fastcall, Model_SetAlpha, (void* inst, u8 alpha));
RE_FUNC(0x00497090, void, __thiscall, Players_Tint, (Players* p, u32 n, f32 dt));
RE_FUNC(0x004D0CC0, void, __fastcall, EngineGlow_Update, (struct EngineGlow* glow, const HalVec3* velocity, f32 dt));
RE_FUNC(0x004D0910, struct EngineGlow*, __fastcall, EngineGlow_Create, (ModelInst* inst, u32 unused));
RE_FUNC(0x00496D90, void, __thiscall, Players_SetUpLights, (Players* p, u32 n));
RE_FUNC(0x00505601, void*, __cdecl, crt_new, (size_t size));
RE_FUNC(0x004897E0, void, __thiscall, Players_SetCamDistanceBits, (Players* p, u32 bits));
RE_FUNC(0x00489800, void, __fastcall, Players_SetGravity, (Players* p));
RE_FUNC(0x004EFA30, void, __thiscall, Players_InitRumble, (Players* p, u32 n));
RE_FUNC(0x004D1680, void, __fastcall, EngineTrail_Reset, (u8 n));
RE_FUNC(0x004EF910, void, __thiscall, Players_Rumble, (Players* p, u32 n, u32 kind));
RE_FUNC(0x004EF9E0, void, __thiscall, Players_StopRumble, (Players* p, u32 n));

RE_VAR(0x00548928, Camera[4], g_Cameras);                  // [player * 2 + slot]

void __thiscall Players_Remove(Players* p, s32 n);
CraftVars* __thiscall Players_Create(Players* p, u32 n, u32 type);
void __thiscall Players_SetUpModel(Players* p, u32 n);
void __thiscall Players_Respawn(Players* p, u32 n);
void __thiscall Players_Reset(Players* p, u32 n);
void __thiscall Players_ApplyCheats(Players* p, s32 n);
void __thiscall Players_Kill(Players* p, u32 n, u32 kind, const void* hit);
void __thiscall Players_SayDeathLine(Players* p, u32 n);
void __fastcall Craft_Explode(CraftObj* v);

static inline u32 FloatBits(f32 x)
{
    union { f32 f; u32 u; } bits = { x };
    return bits.u;
}

// Takes a node of the craft's model into `slot` and puts it back to its resting matrix.
static void Craft_TakePart(CraftObj* v, const char* name, u32 slot)
{
    ModelNode* def;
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
        v->inst->room = room;
    }
    static const char* const names[4] = { "gn1", "gn2", "gn3", "gn4" };
    for (s32 i = 0; i < 4; i++) {
        s32 group;
        if (Model_CountLocators(v->inst, names[i], &group))
            v->guns[i] = (u8)group;
        else
            v->guns[i] = 0xff;
    }
    if (c->craftType == CRAFT_GIAN) {
        Craft_TakePart(v, "GnPrm1", 0);
        Craft_TakePart(v, "GnPrm2", 1);
        Craft_TakePart(v, "GnScdBrl", 2);
    }
    if (c->craftType == CRAFT_AAT) {
        Craft_TakePart(v, "Barrel_F", 0);
        Craft_TakePart(v, "Side_Gun", 1);
        Craft_TakePart(v, "Turret", 3);
    }
    if (c->craftType == CRAFT_GUNBOAT) {
        Craft_TakePart(v, "GnPrmBrl", 0);
        Craft_TakePart(v, "GnScdBrl", 2);
        Craft_TakePart(v, "GnPrmTrt", 3);
    }
    if (c->craftType == CRAFT_FLASH)
        Craft_TakePart(v, "Gun", 0);
    if (c->craftType == CRAFT_SWAMP)
        Craft_TakePart(v, "guns", 0);
    CollideHit hit;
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
    u32 type = c->craftType;
    HalQuat q = v->quat;
    u32 view = v->view;
    u16 room = v->inst->room;
    Camera_StopBlend(n);
    Players_Remove(&g_Players, n);
    if (g_LevelHasRooms) {
        if (g_StartLevel == 0x12) {
            for (;;) {
                type++;
                if (type == CRAFT_ROYAL) {
                    type = CRAFT_INFILTRATOR;
                    break;
                }
                if (type >= 12)
                    type = CRAFT_STAP;
                else if (type == CRAFT_CRUISER || type == CRAFT_NABOO || type == CRAFT_INFILTRATOR)
                    break;
            }
        } else if (type == CRAFT_GIAN) {
            type = CRAFT_FLASH;
        } else {
            type = (type != CRAFT_FLASH) + 1;
        }
    } else {
        type = c->craftType == CRAFT_STAP ? CRAFT_NABOO : CRAFT_STAP;      // the record has just been cleared, so 1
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
    v->inst->room = room;
    CollideHit hit;
    v->floor = (f32)Craft_GetHeight(v, &hit);
    v->floorNormal = hit.normal;
    v->view = view;
    Camera_EndCockpit(n);
    Camera_EndTargetView(n);
    Camera_Start(0, (u8)v->view, id);         // Quirk: always the first player, also below.
    Sound_SnapListener();
    Players_ApplyCheats(&g_Players, 0);
}
RE_HOOK(0x0048C990, Players_SwitchCraft);

// Puts the craft into one of another type where it is.
void __stdcall Players_ChangeCraft(u32 n, u32 type)
{
    CraftVars* c = n < 2 ? g_PlayerCraft[n] : NULL;
    CraftObj* v = c->obj;
    u8 takenOver = (c->statusFlags & CRAFTST_CHANGES_CRAFT) != 0;
    u32 saved348[12];
    __builtin_memcpy(saved348, &v->door, sizeof saved348);
    union { HalMatrix m; u32 frame[12]; CollideHit hit; } saved;
    u16 room = 0xffff;
    __builtin_memcpy(saved.frame, v, sizeof saved.frame);
    HalQuat q = v->quat;
    if (g_LevelHasRooms && v->inst)
        room = v->inst->room;
    u32 view = v->view;
    Camera_StopBlend(n);
    Players_Remove(&g_Players, n);
    Players_Create(&g_Players, n, type);
    u32 id = g_PlayerObjIds[n];
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    v = c->obj;
    if (!((g_LoopFlags & 0x2000) && g_StartLevel == 3 && c->craftType == CRAFT_SWAMP))
        __builtin_memcpy(v, saved.frame, sizeof saved.frame);
    v->quat = q;
    Craft_ApplyQuat(v, &saved.m, Craft_QuatLengthSq(v));
    if (g_LevelHasRooms) {
        if (room != 0xffff) {
            v->inst->room = room;
        } else {
            HalVec3 pos;
            pos.x = (f32)((long double)v->body.frame.pos.x * 0.1f + g_LevelData->header->origin.x);
            pos.y = (f32)((long double)v->body.frame.pos.z * 0.1f + g_LevelData->header->origin.y);
            pos.z = (f32)(g_LevelData->header->origin.z - (long double)v->body.frame.pos.y * 0.1f);
            s16 found = Room_Find(&pos, 0xffff);
            v->inst->room = found;
        }
    }
    v->floor = (f32)Craft_GetHeight(v, &saved.hit);
    v->floorNormal = saved.hit.normal;
    v->view = view;
    Sound_SnapListener();
    if (takenOver) {
        c->statusFlags |= CRAFTST_IN_HANGAR | CRAFTST_CHANGES_CRAFT;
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
    const u32 name = (g_OptionFlags & 0x80000) && c->craftType == CRAFT_GIAN ? g_CraftModelAlt[g_StartLevel == 5]
                                                              : g_CraftModelName[c->craftType];
    Actor_LoadCraftModel(RE_IMAGE_PTR(name));
    ModelInst* inst = Model_CreateInst(RE_IMAGE_PTR(name), NULL);
    v->inst = inst;
    obj->inst = inst;
    inst = v->inst;
    long double scale = (long double)*(f32*)&inst->def->scale * 0.008f;
    v->scale = hal_Rounded(scale);
    if (c->craftType == CRAFT_INFILTRATOR)
        v->scale = hal_Rounded(scale * 0.4f);
    if (c->craftType == CRAFT_GIAN && (g_OptionFlags & 0x80000))
        v->scale = hal_Rounded((long double)v->scale * 1.2f);
    v->radius = (f32)((long double)inst->def->drawScale * v->scale);
    List_Insert(g_ObjLists[0], obj);
    List_Insert(g_HitList, obj);
    Obj_SetSide(obj, SIDE_FRIEND);
    v->emitterOn = 1;
    v->emitter2On = 0;
    Players_SetUpLights(p, n);
    v->glow = EngineGlow_Create(v->inst, 0);
    v->shadow = NULL;

    // The shadow and the engine sound, by type.
    u8 shadows = g_HasGround || g_LevelHasRooms;
    u32 kind = 0;
    f32 width = 0.0f, length = 0.0f, strength = 1.0f;
    switch (c->craftType) {
    case CRAFT_STAP: sound = 1;    kind = 4;  width = length = 2.0f; strength = 0.25f; break;
    case CRAFT_GIAN:
        if (!shadows)
            break;
        if (g_OptionFlags & 0x80000) {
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
    case CRAFT_FLASH: sound = 7;    kind = 10; width = length = 1.7f; strength = 0.25f; break;
    case CRAFT_NABOO: sound = 0x1c; kind = 0;  width = length = 2.8f; break;
    case CRAFT_GUNBOAT:
        sound = 9;
        if (shadows)
            v->shadow = NULL;
        break;
    case CRAFT_CRUISER: sound = 0x20; kind = 9;  width = length = 4.0f; break;
    case CRAFT_BOMBER: sound = 0x1b; kind = 12; width = length = 4.0f; break;
    case CRAFT_AAT: sound = 0;    kind = 6;  width = length = 3.9f; strength = 0.25f; break;
    case CRAFT_SWAMP:
        sound = 0x26;
        if (shadows)
            v->shadow = NULL;
        break;
    case CRAFT_ROYAL: sound = 0x21; kind = 0;  width = length = 2.8f; break;
    case CRAFT_INFILTRATOR: sound = 0xa;  kind = 7;  width = length = 4.5f; break;
    }
    if (shadows && width != 0.0f) {
        Shadow* shadow = Shadow_Create((u8)kind, FloatBits(width), FloatBits(length));
        v->shadow = shadow;
        if (shadow)
            shadow->sunFactor = strength;
    }

    if (!(g_LoopFlags & 0x2000)) {
        Sfx_AddEmitter(&v->emitter, v, &v->body.frame.up, (u32)sound);
        u32 type = c->craftType;
        if (type == CRAFT_GUNBOAT || type == CRAFT_SWAMP) {
            Sfx_AddEmitter(&v->emitter2, v, &v->body.frame.up, type == CRAFT_GUNBOAT ? 0x30 : 0x31);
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
    v->invertedTime = 0.0f;
    v->hangar = 0;
    v->grip = 1.0f;
    v->turnBackTime = 0.0f;
    v->insidePos = none;
    v->recoilTime = 0.0f;
    v->recoil = 0.0f;
    v->fallHeight = 0.0f;
    v->startDelay = 0.0f;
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
    v->hangarOther = 0;
    v->hangarChoice = 0;
    v->death = 0;
    v->recharging = 0;
    v->engineSound = -1;
    v->unk_418 = 0xffffffff;
    v->rammed = 0xffff;
    v->scenery = 0xffff;
    v->player = n;

    void (__fastcall* tune)(CraftVars* cv);
    s32 (__fastcall* handler)(GameObj* obj, s32 msg, void* data);
    switch (type) {
    case CRAFT_STAP: tune = CraftTuning_Stap; handler = CraftStap_Handler; break;
    case CRAFT_GIAN: tune = g_LevelHasRooms ? CraftTuning_Gian : CraftTuning_GianOutside; handler = CraftGian_Handler; break;
    case CRAFT_FLASH: tune = g_LevelHasRooms ? CraftTuning_Flash : CraftTuning_FlashOutside; handler = CraftFlash_Handler; break;
    case CRAFT_GUNBOAT: tune = CraftTuning_Gunboat; handler = CraftGunboat_Handler; break;
    case CRAFT_CRUISER: tune = CraftTuning_Cruiser; handler = CraftCruiser_Handler; break;
    case CRAFT_BOMBER: tune = CraftTuning_Bomber; handler = CraftBomber_Handler; break;
    case CRAFT_AAT: tune = CraftTuning_Aat; handler = CraftAat_Handler; break;
    case CRAFT_SWAMP: tune = CraftTuning_Swamp; handler = CraftSwamp_Handler; break;
    case CRAFT_ROYAL: tune = CraftTuning_Royal; handler = CraftRoyal_Handler; break;
    case CRAFT_INFILTRATOR: tune = CraftTuning_Infiltrator; handler = CraftInfiltrator_Handler; break;
    default: tune = CraftTuning_Naboo; handler = CraftNaboo_Handler; break;   // type 4 and anything else
    }
    p->craft[n]->tune = tune;
    Players_Respawn(p, n);
    ObjId id = Obj_Create((void*)handler, p->craft[n], 4, 0x64);
    Players_SetUpModel(p, n);
    p->objId[n] = id;
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    c->obj->id = id;
    v->view = 1;
    c = n < 2 ? p->craft[n] : NULL;
    u8 warned = (c->statusFlags & CRAFTST_RECHARGES) != 0;
    v->recharging = warned;
    // Quirk: a player number above 1 reads through a null pointer.
    c = n < 2 ? p->craft[n] : NULL;
    if (c->statusFlags & CRAFTST_WATER)
        Players_SetCamDistanceBits(p, 0x42700000);     // 60.0f
    else
        Players_SetGravity(p);
    Players_InitRumble(p, n);
    return p->craft[n];
}
RE_HOOK(0x0048A580, Players_Create);

// Draws a craft, fading with the camera's distance to it, its trail and its shadow.
void __thiscall Players_Draw(Players* p, u32 n, ModelView* view)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = c->obj;
    f32 fade = (f32)Camera_GetCraftFade(n);
    if (!(fade < 0.0f || fade > 0.0f)) {
        Model_FreeSphere(v->inst);
        return;
    }
    if (fade > 1.0f)
        fade = 1.0f;
    Model_SetAlpha(v->inst, (u8)(s32)((long double)fade * 255.0f));
    v->fade = fade;
    c = n < 2 ? g_PlayerCraft[n] : NULL;
    if (c->statusFlags & CRAFTST_EXPLODED)
        return;
    if (g_StartLevel == 0x12) {
        c = n < 2 ? g_PlayerCraft[n] : NULL;
        if (c->statusFlags & CRAFTST_DYING)
            return;
    }
    f32 radius = (f32)((long double)v->radius + v->radius);
    if (!Model_Draw(view, v->inst, NULL, radius, 3))
        return;
    Players_Tint(p, n, ((const ModelViewsMsg*)view)->seconds);
    if (v->glow)
        EngineGlow_Update(v->glow, &v->body.vel, ((const ModelViewsMsg*)view)->seconds);
    if (!v->shadow || !Camera_ShowsCraft(v->player))
        return;
    CraftVars* own = n < 2 ? p->craft[n] : NULL;
    u32 flags = own->statusFlags & CRAFTST_UNDER_BRIDGE;
    u32 room = v->inst->room;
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
    c->statusFlags = warned ? c->statusFlags | CRAFTST_RECHARGES : c->statusFlags & ~(u32)CRAFTST_RECHARGES;
    v->maxPitch = c->maxPitch;
    v->minPitch = c->minPitch;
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
    union { HalMatrix m; CollideHit hit; } work;
    Craft_ApplyQuat(v, &work.m, Craft_QuatLengthSq(v));
    Hud_Reset();
    v->floor = (f32)Craft_GetHeight(v, &work.hit);
    v->floorNormal = work.hit.normal;
    Secondary_StopAll();
    Secondary_InitFromConfig(0, 0);
    Sound_SnapListener();
    EngineTrail_Reset(0);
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
    if (c->statusFlags & CRAFTST_LEVEL_GUNS) {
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
    u32 type = c->craftType;
    if (type != CRAFT_GIAN && type != CRAFT_AAT && type != CRAFT_GUNBOAT && type != CRAFT_FLASH && type != CRAFT_SWAMP) {
        __builtin_memcpy(out, &c->obj->body, sizeof(ObjBody));
        return;
    }
    u32 gun;
    if (type != CRAFT_AAT && (type != CRAFT_GUNBOAT || Secondary_IsBusy(0)) && c->craftType != CRAFT_FLASH)
        gun = 2;
    else
        gun = c->craftType == CRAFT_GUNBOAT ? 3 : 0;
    Craft_GetGunFrame(c, gun, out);
    if (c->craftType != CRAFT_AAT && c->craftType != CRAFT_GUNBOAT)
        out->frame.pos = c->obj->body.frame.pos;
}
RE_HOOK(0x0048DFF0, Craft_GetSecondaryFrame);

// The upgrades a craft has, from the bonus cheats: one bit each in Players.unk_13c, with a factor in unk_140.
void __thiscall Players_ApplyUpgrades(Players* p, u32 n)
{
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = c->obj;
    f32* row = p->upgradeFactors[n];
    u8 bits = (u8)g_TechItems;
    if (bits & TECH_ADV_BLASTERS) {
        row[UPGRADE_BLASTERS] = 1.3f;
        p->upgrades |= 1 << UPGRADE_BLASTERS;
    }
    switch (c->secondaryType) {
    case SECONDARY_MISSILE:
        if ((g_TechItems & TECH_SEEKER_MISSILES) || (g_OptionFlags & 0x800000)) {
            row[UPGRADE_SEEKER_MISSILES] = 1.0f;
            p->upgrades |= 1 << UPGRADE_SEEKER_MISSILES;
            c->secondaryType = SECONDARY_HOMING_MISSILE;
        } else if ((g_TechItems & TECH_ADV_MISSILES) || (g_OptionFlags & 0x2000000)) {
            row[UPGRADE_MISSILES] = 1.0f;
            p->upgrades |= 1 << UPGRADE_MISSILES;
        }
        break;
    case SECONDARY_TORPEDO:
        if ((g_TechItems & TECH_SEEKER_CLUSTER) || (g_OptionFlags & 0x1000000)) {
            row[UPGRADE_SEEKER_CLUSTER] = 1.0f;
            p->upgrades |= 1 << UPGRADE_SEEKER_CLUSTER;
            c->secondaryType = SECONDARY_HOMING_CLUSTER;
        } else if ((g_TechItems & TECH_SEEKER_TORPEDOES) || (g_OptionFlags & 0x800000)) {
            row[UPGRADE_SEEKER_TORPEDOES] = 1.0f;
            p->upgrades |= 1 << UPGRADE_SEEKER_TORPEDOES;
            c->secondaryType = SECONDARY_HOMING_TORPEDO;
        } else if ((g_TechItems & TECH_ADV_TORPEDOES) || (g_OptionFlags & 0x2000000)) {
            row[UPGRADE_TORPEDOES] = 1.0f;
            p->upgrades |= 1 << UPGRADE_TORPEDOES;
        }
        break;
    case SECONDARY_BOMB:
    case SECONDARY_LOBBED_BOMB:
        if ((g_TechItems & TECH_ADV_BOMBS) || (g_OptionFlags & 0x200000)) {
            row[UPGRADE_BOMBS] = 1.0f;
            p->upgrades |= 1 << UPGRADE_BOMBS;
        }
        break;
    }
    if ((g_TechItems & TECH_ADV_SHIELD) || (g_OptionFlags & 0x80000000)) {
        row[UPGRADE_SHIELD] = 1.0f;
        p->upgrades |= 1 << UPGRADE_SHIELD;
        long double shield = (long double)c->maxShield * 1.1f;
        c->maxShield = (f32)shield;
        v->shield = (f32)shield;
    }
    if ((g_TechItems & TECH_FAST_RELOAD) || (g_OptionFlags & 0x100000)) {
        row[UPGRADE_RELOAD] = 0.85f;
        p->upgrades |= 1 << UPGRADE_RELOAD;
    }
    if (g_OptionFlags & 0x8000) {
        c->maxAmmo <<= 1;
        v->ammo = c->maxAmmo;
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
    if (!v->emitter2On && (c->craftType == CRAFT_GUNBOAT || c->craftType == CRAFT_SWAMP)) {
        Sfx_AddEmitter(&v->emitter2, v, &v->body.frame.up, c->craftType == CRAFT_GUNBOAT ? 0x30 : 0x31);
        v->emitter2Bend = 0.0f;
        v->emitter2On = 1;
    }
    gsys_FFStub_424d00();
    GameObj* obj = Obj_Get(v->id);
    List_Insert(g_ObjLists[0], obj);
    List_Insert(g_HitList, obj);
    if (v->inst)
        EngineTrail_Reset(0);
    v->speed = c->minSpeed;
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
        c->tune(c);
    RE_ARRAY(0x0054CA38, u32)[n] = 0;
    ControlParams_InitForCraft(control, 0);
    if (c->statusFlags & CRAFTST_GROUND)
        control->unk_48 = 0;
    if (c->craftType == CRAFT_STAP)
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

    v->shield = c->maxShield;
    v->ammo = c->maxAmmo;
    Players_ApplyUpgrades(p, n);
    Sound_SnapListener();
}
RE_HOOK(0x0048B710, Players_Reset);

// Puts the craft at the start of the level, or where it was saved, and starts everything that goes with it.
void __thiscall Players_Respawn(Players* p, u32 n)
{
    Players_Reset(p, n);
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    v->maxPitch = c->maxPitch;
    v->minPitch = c->minPitch;

    HalMatrix m;
    const CraftPoint* start = NULL;
    if (p->restartPoint[n] == NULL) {
        start = (const CraftPoint*)L3d_FindByName("player_StartPosition");
        if (start) {
            v->body.frame.pos = start->pos;
            Frame_SetRotation(&v->body.frame, start->euler.x, start->euler.y, start->euler.z);
            Frame_ToMatrix(&m, &v->body.frame, 1.0f);
            p->ceiling = start->ceiling;
            p->defaultHeight = start->defaultHeight;
        }
    }
    if (!start) {
        const CraftPoint* saved = p->restartPoint[n];
        if (saved) {
            v->body.frame.pos = saved->pos;
            saved = p->restartPoint[n];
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
            p->ceiling = -255.0f;
            p->defaultHeight = 99999.0f;
        }
        Frame_ToMatrix(&m, &v->body.frame, 1.0f);
    }

    if (g_HasGround && (c->statusFlags & CRAFTST_GROUND)) {
        long double h;
        if (c->statusFlags & CRAFTST_WATER)
            h = Terrain_SurfaceHeight(NULL, v->body.frame.pos.x, v->body.frame.pos.z);
        else
            h = Ground_Height(&v->body.frame.pos, 0xffff, NULL);
        v->body.frame.pos.y = (f32)(h - ((long double)c->hoverHeight + 1.0f));
    }
    hal_QuatFromMtx(&m, &v->quat);
    Craft_ApplyQuat(v, &m, Craft_QuatLengthSq(v));

    if (v->inst) {
        Players_SetUpModel(p, n);
        Hud_Reset();
        CollideHit hit;
        v->floor = (f32)Craft_GetHeight(v, &hit);
        v->floorNormal = hit.normal;
        EngineTrail_Reset(0);
    }
    if (!g_LevelHasRooms)
        v->startDelay = 5.0f;
    else
        v->startDelay = 0.0f;
    g_CraftTime = 0.0f;
    Camera_EndCockpit(n);
    Camera_EndTargetView(n);
    Secondary_InitFromConfig(0, 0);
    Callouts_Init(&p->callouts);
    p->callouts.timer = 0.0f;
    p->callouts.last = 0xffffffff;
    Sound_SnapListener();
    for (s32 i = 0; i < 5; i++)
        __builtin_memset(&v->knocks[i], 0, offsetof(CraftKnock, once));
    Players_ApplyCheats(p, n);
}
RE_HOOK(0x0048BA20, Players_Respawn);

// A hit on a player craft: the shield goes down, and at nothing it dies.
void __thiscall Players_Damage(Players* p, u32 n, DamageMsg* msg)
{
    if (!(g_CraftTime > 2.5f) || GameLoop_IsEnding())
        return;
    CraftVars* c = n < 2 ? p->craft[n] : NULL;
    CraftVars* c2 = n < 2 ? p->craft[n] : NULL;
    CraftObj* v = c2->obj;
    if ((g_LoopFlags & 0x4000) || g_InCutscene)
        return;
    if (c->statusFlags & (CRAFTST_IN_HANGAR | CRAFTST_DYING | CRAFTST_EXPLODED))
        return;
    if (!(v->shield >= 0.0f)) {
        Players_Kill(p, 0, CRAFTDEATH_EXPLODES, NULL);        // Quirk: always the first player.
        return;
    }
    v->shield = (f32)(v->shield - (long double)(s32)msg->damage);
    const ShotHit* hit = msg->hit;
    if (hit && msg->kind >= 0xe && !(v->speed < c->cruiseSpeed)) {
        if (hit->kind == HITTYPE_STATIC) {
            msg->sound = 0x63;
            Players_Rumble(p, n, 7);
        } else if (hit->kind == HITTYPE_OBJECT) {
            Players_Rumble(p, n, 7);
            msg->sound = 0x63;
        }
    }
    if (msg->damage == 0)
        return;
    if (msg->kind < DAMAGE_RAM) {
        msg->sound = 0x67;
        Players_Rumble(p, n, msg->kind == 6 ? 7 : 0);
    }
    if (msg->kind == DAMAGE_WATER)
        msg->sound = 0x64;
    else if (msg->kind == DAMAGE_GROUND)
        msg->sound = 0x62;

    if (!(v->shield > 0.0f)) {
        hit = msg->hit;
        if (hit) {
            if ((c->statusFlags & CRAFTST_FLIES) && hit->kind == HITTYPE_STATIC) {
                Players_Kill(p, n, CRAFTDEATH_SCENERY, hit);
                return;
            }
            if (g_HasGround && (c->statusFlags & CRAFTST_GROUND) && hit->kind == HITTYPE_WATER) {
                Players_Kill(p, n, CRAFTDEATH_GROUND, hit);
                return;
            }
        }
        if ((long double)v->floor - v->body.frame.pos.y > c->nearGroundHeight)
            Players_Kill(p, n, CRAFTDEATH_FALLS, hit);
        else
            Players_Kill(p, n, CRAFTDEATH_EXPLODES, NULL);
        return;
    }
    if (v->recharging) {
        long double left = (long double)v->shield / c->maxShield;
        if (!(left >= 0.25f)) {
            Callouts_SayOnce(&p->callouts, 0x34a, 0);
            Callouts_SayOnce(&p->callouts, 0x1cb, 1);
            v->recharging = 0;
            c->statusFlags &= ~(u32)CRAFTST_RECHARGES;
        } else if (!(left >= 0.5f)) {
            Callouts_SayOnce(&p->callouts, 0x1ca, 1);
        }
    }
}
RE_HOOK(0x0048BE50, Players_Damage);

// The craft dies. kind: 0 at once, 1 it falls first, 2 against scenery, 3 on the ground.
void __thiscall Players_Kill(Players* p, u32 n, u32 kind, const void* hit)
{
    Speech_FadeOut();
    Speech_Enable();
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    v->death = (u8)kind;
    c->statusFlags |= CRAFTST_DYING;
    g_FallExploded = 0;
    if (kind == CRAFTDEATH_EXPLODES || kind == CRAFTDEATH_SCENERY) {
        c->statusFlags |= CRAFTST_EXPLODED;
        ShadowObj_CreateFading(3, v->body.frame.pos.x, v->body.frame.pos.z, 0x40800000, 0x40800000, 0.2f);
    }
    Craft_Explode(v);
    c->deadTime = 3.0f;
    if (!g_LevelHasRooms) {
        Camera_StartWatch(n, v->id, kind, hit);
    } else {
        v->body.vel.x = v->body.vel.y = v->body.vel.z = 0.0f;
        v->turnRate.x = v->turnRate.y = v->turnRate.z = 0.0f;
    }
    if (kind == CRAFTDEATH_GROUND)
        v->body.vel.x = v->body.vel.y = v->body.vel.z = 0.0f;
    Players_SayDeathLine(p, n);
    Secondary_StopAll();
}
RE_HOOK(0x0048C2B0, Players_Kill);

// What a dead craft does: falls, explodes, and in the end comes back if there are lives left.
void __thiscall Players_UpdateDead(Players* p, u32 n, f32 dt)
{
    if (p->lives[n] == 0)
        return;
    CraftVars* c = p->craft[n];
    CraftObj* v = c->obj;
    long double t = (long double)c->deadTime - dt;
    c->deadTime = (f32)t;
    if (!(t > 0.0f)) {
        if (!(g_OptionFlags & 0x4000))
            p->lives[n]--;
        g_StatsLives--;
        if (p->lives[n] == 0) {
            GameLoop_RequestEnd(0);
            return;
        }
        Players_Respawn(p, n);
        if (!g_LevelHasRooms)
            Camera_EndWatch(n);
        Camera_Start(n, (u8)v->view, v->id);
        g_StartDelay = 1.0f;
        Callouts_Init(&p->callouts);
        v->recharging = (c->statusFlags & CRAFTST_RECHARGES) != 0;
        return;
    }
    if (g_LevelHasRooms) {
        if (!(c->statusFlags & CRAFTST_EXPLODED)) {
            c->deadTime = 2.0f;
            c->statusFlags |= CRAFTST_EXPLODED;
        }
    } else if (v->death == CRAFTDEATH_FALLS && !(c->statusFlags & CRAFTST_EXPLODED)) {
        Players_Rumble(p, n, 0xb);
        if (!((long double)Ground_Height(&v->body.frame.pos, 0xffff, NULL) - v->body.frame.pos.y >= 2.0f)) {
            c->deadTime = 2.0f;
            v->body.vel.x = v->body.vel.y = v->body.vel.z = 0.0f;
            c->statusFlags |= CRAFTST_EXPLODED;
            CollideHit hit;
            v->body.frame.pos.y = (f32)Ground_Height(&v->body.frame.pos, v->inst->room, &hit);
            if (hit.type == HITTYPE_WATER) {
                Sfx_PlayAt(v, 0x64);
            } else {
                Sfx_PlayAt(v, 0x62);
                if (!g_FallExploded)
                    ShadowObj_CreateFading(3, v->body.frame.pos.x, v->body.frame.pos.z, 0x40800000, 0x40800000, 0.2f);
            }
        } else {
            HalQuat spin, turned;
            c->deadTime = 10.0f;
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
    if ((c->statusFlags & CRAFTST_EXPLODED) && !g_FallExploded) {
        Craft_Explode(v);
        g_FallExploded = 1;
        Players_Rumble(p, n, 0xc);
    }
}
RE_HOOK(0x0048C4C0, Players_UpdateDead);
