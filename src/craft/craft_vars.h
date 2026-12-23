// The variables of a player craft and of its object. Only what has been looked at is named.
// ghidra: 94
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"
#include "musyx/types.h"

struct LevelActor;
struct Shadow;
struct EngineGlow;

// A push after a collision, over some time.
typedef struct CraftKnock {
    HalVec3 push;               /* +0x00 */
    f32 time;                   /* +0x0c seconds left */
    u8 once;                    /* +0x10 */
    u8 spins;                   /* +0x11 */
    u8 unk_12[2];
} CraftKnock;                   /* 0x14 */
RE_LAYOUT(CraftKnock, 0x14);

// The variables of the craft's object.
typedef struct CraftObj {
    ObjBody body;               /* +0x000 */
    ModelInst* P32 inst;        /* +0x030 */
    f32 shield;                 /* +0x034 */
    f32 unk_38, unk_3c, unk_40;
    HalVec3 right;              /* +0x044 */
    HalVec3 angles;             /* +0x050 degrees: pitch, heading, roll */
    HalVec3 turnRate;           /* +0x05c */
    HalQuat quat;               /* +0x068 the attitude */
    f32 speed;                  /* +0x078 */
    f32 rawSpeed;               /* +0x07c before the grip is taken off */
    struct Shadow* P32 shadow;  /* +0x080 */
    struct EngineGlow* P32 glow; /* +0x084 */
    SND_EMITTER emitter;        /* +0x088 */
    SND_EMITTER emitter2;       /* +0x0d0 */
    u8 emitterOn;               /* +0x118 */
    u8 emitter2On;              /* +0x119 */
    u8 unk_11a[2];
    f32 emitter2Bend;           /* +0x11c */
    HalVec3 floorNormal;        /* +0x120 of what is below, water too */
    f32 floor;                  /* +0x12c its height */
    f32 ground;                 /* +0x130 the height of the ground */
    HalVec3 groundNormal;       /* +0x134 */
    u32 player;                 /* +0x140 */
    f32 reload;                 /* +0x144 seconds to the next shot */
    u32 unk_148;
    u8 shots;                   /* +0x14c counts the shots, for the gun that is next */
    u8 shots2;                  /* +0x14d of the secondary weapon */
    u8 unk_14e[2];
    u32 ammo;                   /* +0x150 of the secondary weapon */
    f32 reload2;                /* +0x154 */
    f32 levelTime;              /* +0x158 seconds in which the craft turns to levelQuat */
    HalQuat levelQuat;          /* +0x15c */
    HalVec3 roomColor;          /* +0x16c follows the room's */
    HalLight lights[5];         /* +0x178 the sun, the room, and three near ones */
    f32 bank;                   /* +0x2cc of the parts, degrees */
    f32 turret;                 /* +0x2d0 degrees */
    u8 guns[4];                 /* +0x2d4 locator groups, 0xff none */
    ModelNode* P32 partDefs[4]; /* +0x2d8 the moving parts in the model */
    ModelInstNode* P32 parts[4]; /* +0x2e8 and in the instance */
    ObjId id;                   /* +0x2f8 */
    ObjId target;               /* +0x2fc 0xffff none */
    HalVec3 aimPos;             /* +0x300 */
    f32 scale;                  /* +0x30c */
    f32 radius;                 /* +0x310 */
    HalVec3 zoneNormal;         /* +0x314 of the zone the craft is leaving */
    HalVec3 zonePoint;          /* +0x320 the nearest place of its edge */
    f32 zoneLimit;              /* +0x32c */
    struct LevelActor* P32 zoneActor; /* +0x330 where the craft turns to */
    f32 maxPitch;               /* +0x334 */
    f32 minPitch;               /* +0x338 */
    f32 fade;                   /* +0x33c */
    u32 view;                   /* +0x340 the camera mode the player chose */
    f32 unk_344;                /* +0x344 seconds, runs down */
    ObjBody door;               /* +0x348 the place in the hangar's door */
    u32 hangar;                 /* +0x378 */
    u8 doorSide;                /* +0x37c which of the two */
    u8 unk_37d;
    u8 unk_37e;
    u8 unk_37f;
    f32 grip;                   /* +0x380 0..1, for one frame */
    f32 turnBackTime;           /* +0x384 */
    HalVec3 insidePos;          /* +0x388 the last place inside the level */
    u8 death;                   /* +0x394 its kind */
    u8 unk_395[3];
    f32 recoilTime;             /* +0x398 */
    f32 recoil;                 /* +0x39c how far the guns slide */
    f32 fallHeight;             /* +0x3a0 where a fall began */
    f32 unk_3a4;                /* +0x3a4 seconds */
    f32 coastTime;              /* +0x3a8 */
    f32 straightTime;           /* +0x3ac */
    u8 unk_3b0[4];
    CraftKnock knocks[5];       /* +0x3b4 */
    u32 unk_418;
    u32 unk_41c;
    u8 recharging;              /* +0x420 the shield, after its warning */
    u8 unk_421[3];
    s32 engineSound;            /* +0x424 -1 none */
    f32 sinceTouch;             /* +0x428 seconds */
    ObjId rammed;               /* +0x42c the object hit last, 0xffff none */
    u32 scenery;                /* +0x430 the static object hit last, 0xffff none */
    f32 effects[8];             /* +0x434 of the craft type (ai/craft_types.c) */
} CraftObj;                     /* 0x454 */
RE_LAYOUT(CraftObj, 0x454);
_Static_assert(offsetof(CraftObj, floorNormal) == 0x120, "CraftObj");
_Static_assert(offsetof(CraftObj, lights) == 0x178, "CraftObj");
_Static_assert(offsetof(CraftObj, id) == 0x2f8, "CraftObj");
_Static_assert(offsetof(CraftObj, zoneActor) == 0x330, "CraftObj");
_Static_assert(offsetof(CraftObj, grip) == 0x380, "CraftObj");
_Static_assert(offsetof(CraftObj, scenery) == 0x430, "CraftObj");

typedef struct CraftVars {
    HalVec3 move;               /* +0x00 of this frame, like the next three */
    HalVec3 turn;               /* +0x0c */
    HalVec3 stick;              /* +0x18 the turn the player asks for */
    f32 throttle;               /* +0x24 */
    HalVec3 mount[4];           /* +0x28 */
    f32 mountWeight[4];         /* +0x58 */
    s32 numMounts;              /* +0x68 */
    union {
        CraftObj* P32 obj;      /* +0x6c */
        s32 unk_6c;             /* the same, as the cameras read it */
    };
    f32 unk_70;                 /* the lowest speed */
    f32 unk_74;                 /* the highest */
    f32 unk_78;                 /* without throttle */
    f32 unk_7C;
    f32 unk_80;
    f32 unk_84;
    f32 unk_88;
    f32 unk_8C;
    f32 unk_90;
    f32 unk_94;
    f32 unk_98;
    f32 unk_9C;
    f32 unk_A0;
    f32 unk_A4;
    f32 unk_A8;
    f32 unk_AC;
    f32 unk_B0;
    f32 unk_B4;
    f32 unk_B8;
    f32 unk_BC;
    f32 unk_C0;
    f32 unk_C4;
    f32 unk_C8;
    f32 unk_CC;
    f32 unk_D0;
    f32 unk_D4;
    f32 unk_D8;
    f32 unk_DC;
    f32 unk_E0;
    f32 unk_E4;
    u16 unk_E8;                 /* +0xe8 the most ammunition */
    u16 unk_EA;
    f32 unk_EC;                 /* the full shield */
    f32 unk_F0;                 /* what it gains in a second */
    f32 unk_F4;                 /* the height it rides at */
    f32 unk_F8;
    f32 unk_FC;
    f32 unk_100;
    f32 unk_104;
    f32 unk_108;
    f32 unk_10C;                /* +0x10c seconds a dead craft still has */
    s32 unk_110;                /* the secondary weapon */
    s32 unk_114;
    s32 type;                   /* +0x118 */
    void* P32 tune;                 /* +0x11c the CraftTuning_ function */
    u32 unk_120;                /* +0x120 */
} CraftVars;                    /* 0x124 */
RE_LAYOUT(CraftVars, 0x124);
_Static_assert(offsetof(CraftVars, unk_120) == 0x120, "CraftVars");

void __fastcall CraftTuning_Unused(CraftVars* cv);
void __fastcall CraftTuning_Type1(CraftVars* cv);
void __fastcall CraftTuning_Type2(CraftVars* cv);
void __fastcall CraftTuning_Type2B(CraftVars* cv);
void __fastcall CraftTuning_Type3(CraftVars* cv);
void __fastcall CraftTuning_Type3B(CraftVars* cv);
void __fastcall CraftTuning_Type4(CraftVars* cv);
void __fastcall CraftTuning_Type5(CraftVars* cv);
void __fastcall CraftTuning_Type6(CraftVars* cv);
void __fastcall CraftTuning_Type7(CraftVars* cv);
void __fastcall CraftTuning_Type8(CraftVars* cv);
void __fastcall CraftTuning_Type9(CraftVars* cv);
void __fastcall CraftTuning_Type10(CraftVars* cv);
void __fastcall CraftTuning_Type11(CraftVars* cv);
