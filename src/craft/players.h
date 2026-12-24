// The two players: their craft records and control parameters.
// ghidra: 96
#pragma once
#include "hal/hal.h"
#include "re/hook.h"
#include "main/object.h"
#include "craft/craft_vars.h"
#include "weapons/shot.h"
#include "world/move.h"

// Handling of a craft. Which fields are which is not known yet, only their types.
typedef struct ControlParams {
    u32 unk_00, unk_04, unk_08, unk_0c, unk_10;
    f32 unk_14;
    u32 unk_18, unk_1c, unk_20;
    f32 unk_24;
    u32 unk_28, unk_2c, unk_30, joystickButtons, unk_38, unk_3c, unk_40, unk_44, unk_48;
    f32 rollButtonGain;
    u32 unk_50;
    f32 sharpTurnGain;
    u32 unk_58, unk_5c, unk_60;
    u32 unk_64;
    f32 unk_68;
    u8 unk_6c;
    u8 pad_6d[3];
    f32 unk_70, unk_74, unk_78, unk_7c, unk_80, unk_84;
} ControlParams;                /* 0x88 */

// One record of the table of presets at 0x52FED0.
typedef struct ControlPreset {
    u16 unk_00, unk_02, unk_04, unk_06, unk_08, unk_0a, unk_0c, unk_0e, unk_10, unk_12, unk_14, unk_16, unk_18,
        unk_1a, unk_1c, unk_1e, unk_20, unk_22, unk_24, unk_26, unk_28, unk_2a, unk_2c, unk_2e;
} ControlPreset;                /* 0x30 */

// The voice lines of the crew: which of three are still waiting to end.
typedef struct Callouts {
    u32 ids[3];
    u8 busy[3];                 /* +0x0c */
    u8 pad_0f;
    f32 timer;                  /* +0x10 */
    u32 last;                   /* +0x14 */
} Callouts;

// A level actor that places the craft: the start of the level or a restart point.
typedef struct CraftPoint {
    u8 unk_00[0x10];            /* as in LevelActor */
    HalVec3 pos;                /* +0x10 */
    HalVec3 euler;              /* +0x1c degrees */
    u8 unk_28[0x3c];
    union {
        u32 craft;              /* +0x64 restart point: the type to change to, 0 none */
        f32 ceiling;             /* start: Players.unk_134 */
    };
    f32 defaultHeight;                 /* start: Players.unk_138 */
} CraftPoint;

// The object at 0x54C558.
typedef struct Players {
    Callouts callouts;
    f32 gravity;            /* +0x18 */
    f32 unk_1c, unk_20;
    ControlParams control[2];   /* +0x24 */
    f32 ceiling, defaultHeight;
    u16 upgrades;
    u16 unk_13e;
    f32 upgradeFactors[2][12];         /* +0x140 */
    const struct CraftPoint* restartPoint[2]; /* +0x1a0 where the players restart, NULL = the level's start */
    CraftVars* craft[2];        /* +0x1a8 */
    u32 objId[2];               /* +0x1b0 0xffff = none */
    s32 lives[2];             /* the lives left */
} Players;                      /* 0x1c0 */
RE_LAYOUT32(Players, 0x1c0);
RE_VAR(0x0054C558, Players, g_Players);
RE_VAR(0x0054C778, CraftVars [2], g_CraftRecords);

// Bits of Players.unk_13c, and the index of the upgrade's factor in unk_140.
enum {
    UPGRADE_BLASTERS         = 0,   // damage
    UPGRADE_SHIELD           = 1,
    UPGRADE_MISSILES         = 2,
    UPGRADE_TORPEDOES        = 3,
    UPGRADE_BOMBS            = 4,
    UPGRADE_SEEKER_MISSILES  = 6,
    UPGRADE_SEEKER_TORPEDOES = 7,
    UPGRADE_SEEKER_CLUSTER   = 8,
    UPGRADE_RELOAD           = 9    // time between the shots
};

// The upgrades that the player has found (0x543082), in the order of Rogue Squadron's.
enum {
    TECH_ADV_BLASTERS     = 0x1,
    TECH_ADV_MISSILES     = 0x2,
    TECH_SEEKER_MISSILES  = 0x4,
    TECH_ADV_TORPEDOES    = 0x8,
    TECH_SEEKER_TORPEDOES = 0x10,
    TECH_SEEKER_CLUSTER   = 0x20,
    TECH_ADV_BOMBS        = 0x40,
    TECH_ADV_SHIELD       = 0x80,
    TECH_FAST_RELOAD      = 0x100
};

#define g_PlayerCraft       g_Players.craft         // [2]
#define g_GameConfig        g_Players.craft[0]
#define g_PlayerObjIds      g_Players.objId         // [2]
#define g_PlayerLives       g_Players.lives[0]

void __thiscall Players_UpdateCraft(Players* p, u32 n, f32 dt);
void __thiscall Players_CreateObject(Players* p, u32 n, GameObj* obj);
void __thiscall Players_Draw(Players* p, u32 n, ModelView* view);
void __thiscall Players_Damage(Players* p, u32 n, DamageMsg* msg);
void __fastcall Craft_FreeVars(u32 unused, u32 unused2, CraftObj* v);
void __fastcall Level_GetBounds(HalVec3* lo, HalVec3* hi, HalVec3* half);
x87_ret __fastcall Ground_Height(const HalVec3* pos, u32 room, CollideHit* out);
x87_ret __fastcall Players_GetExtent(u32 n);
void __fastcall Mtx_GetAngles(const HalMatrix* m, HalVec3* out);
void __fastcall ControlParams_SetCraft(ControlParams* p);
// ghidra: off
void __thiscall ControlParams_InitForCraft(ControlParams* p, u32 unused);
// ghidra: on
void __fastcall Callouts_Init(Callouts* c);
void __thiscall Callouts_Tick(Callouts* c, f32 dt);
// ghidra: off
void __thiscall Callouts_Say(Callouts* c, u32 id, u32 arg);
// ghidra: on
// ghidra: off
u8 __thiscall Callouts_SayOnce(Callouts* c, u32 id, u32 arg);
// ghidra: on
