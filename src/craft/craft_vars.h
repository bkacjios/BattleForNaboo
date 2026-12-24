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

// CraftVars.type, the index of the tables by craft; the names of the models.
enum {
    CRAFT_NONE = 0,
    CRAFT_STAP = 1,             // "stap"
    CRAFT_GIAN = 2,             // "gian"
    CRAFT_FLASH = 3,            // "fspdr"
    CRAFT_NABOO = 4,            // "nstar", the Naboo starfighter
    CRAFT_GUNBOAT = 5,          // "tfwc"
    CRAFT_CRUISER = 6,          // "npc", the police cruiser
    CRAFT_BOMBER = 7,           // "nbmbr"
    CRAFT_AAT = 8,              // "aat"
    CRAFT_SWAMP = 9,            // "swspdr"
    CRAFT_ROYAL = 10,           // "rstar"
    CRAFT_INFILTRATOR = 11,     // "sinf", the Sith infiltrator
};

// CraftVars.unk_120: what the craft can do, set by its tuning, and what happens to it.
enum {
    CRAFTST_BASE          = 0x200033,   // of every craft; the bits 0x1, 0x2 and 0x200000 are not tested by the craft's code
    CRAFTST_FLIES         = 0x4,
    CRAFTST_GROUND        = 0x8,        // a hover craft: follows the ground
    CRAFTST_AUTO_PITCH    = 0x10,       // levels its nose when the stick is let go
    CRAFTST_AUTO_ROLL     = 0x20,       // rolls back when the stick is let go
    CRAFTST_RECHARGES     = 0x40,       // the shield
    CRAFTST_RELOADS       = 0x80,       // the secondary weapon
    CRAFTST_WATER         = 0x100,      // goes on water as well
    CRAFTST_PARTS_CENTRE  = 0x200,      // the banking parts go back
    CRAFTST_SLIDES        = 0x800,      // keeps drifting in a turn
    CRAFTST_UNK_1000      = 0x1000,     // copied into ControlParams
    CRAFTST_LEVEL_GUNS    = 0x2000,     // the guns do not follow the bank
    CRAFTST_KNOCKED       = 0x4000,     // pushed by a collision
    CRAFTST_FREE_PITCH    = 0x8000,     // the pitch is not limited near the ground
    CRAFTST_OUT_OF_BOUNDS = 0x10000,    // being turned back
    CRAFTST_TOUCHING      = 0x40000,    // something, in this frame
    CRAFTST_EXPLODED      = 0x80000,
    CRAFTST_DYING         = 0x100000,
    CRAFTST_HELD_BY_ZONE  = 0x400000,   // a zone of the level steers it
    CRAFTST_IN_HANGAR     = 0x800000,
    CRAFTST_CHANGES_CRAFT = 0x1000000,  // comes back as the craft chosen in the hangar
    CRAFTST_LEAVES_HANGAR = 0x2000000,
    CRAFTST_FALLING       = 0x4000000,  // a hover craft over an edge
    CRAFTST_RIGHTING      = 0x8000000,  // levelling after lying on its side
    CRAFTST_NO_TURN_BACK  = 0x10000000, // not steered at the border
    CRAFTST_ON_WATER      = 0x20000000,
    CRAFTST_UNDER_BRIDGE  = 0x40000000,
};

// CraftObj.death.
enum {
    CRAFTDEATH_EXPLODES = 0,    // at once
    CRAFTDEATH_FALLS    = 1,    // and explodes on the ground
    CRAFTDEATH_SCENERY  = 2,    // flew against it
    CRAFTDEATH_GROUND   = 3
};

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
    ModelInst* inst;        /* +0x030 */
    f32 shield;                 /* +0x034 */
    f32 unk_38, unk_3c, unk_40;
    HalVec3 right;              /* +0x044 */
    HalVec3 angles;             /* +0x050 degrees: pitch, heading, roll */
    HalVec3 turnRate;           /* +0x05c */
    HalQuat quat;               /* +0x068 the attitude */
    f32 speed;                  /* +0x078 */
    f32 rawSpeed;               /* +0x07c before the grip is taken off */
    struct Shadow* shadow;  /* +0x080 */
    struct EngineGlow* glow; /* +0x084 */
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
    ModelNode* partDefs[4]; /* +0x2d8 the moving parts in the model */
    ModelInstNode* parts[4]; /* +0x2e8 and in the instance */
    ObjId id;                   /* +0x2f8 */
    ObjId target;               /* +0x2fc 0xffff none */
    HalVec3 aimPos;             /* +0x300 */
    f32 scale;                  /* +0x30c */
    f32 radius;                 /* +0x310 */
    HalVec3 zoneNormal;         /* +0x314 of the zone the craft is leaving */
    HalVec3 zonePoint;          /* +0x320 the nearest place of its edge */
    f32 zoneLimit;              /* +0x32c */
    struct LevelActor* zoneActor; /* +0x330 where the craft turns to */
    f32 maxPitch;               /* +0x334 */
    f32 minPitch;               /* +0x338 */
    f32 fade;                   /* +0x33c */
    u32 view;                   /* +0x340 the camera mode the player chose */
    f32 invertedTime;                /* +0x344 seconds, runs down */
    ObjBody door;               /* +0x348 the place in the hangar's door */
    u32 hangar;                 /* +0x378 */
    u8 doorSide;                /* +0x37c which of the two */
    u8 hangarOther;
    u8 hangarChoice;
    u8 unk_37f;
    f32 grip;                   /* +0x380 0..1, for one frame */
    f32 turnBackTime;           /* +0x384 */
    HalVec3 insidePos;          /* +0x388 the last place inside the level */
    u8 death;                   /* +0x394 CRAFTDEATH_ */
    u8 unk_395[3];
    f32 recoilTime;             /* +0x398 */
    f32 recoil;                 /* +0x39c how far the guns slide */
    f32 fallHeight;             /* +0x3a0 where a fall began */
    f32 startDelay;                /* +0x3a4 seconds */
    f32 coastTime;              /* +0x3a8 */
    f32 straightTime;           /* +0x3ac */
    u8 unk_3b0[4];
    CraftKnock knocks[5];       /* +0x3b4 */
    u32 rumbleId;
    u32 rumble;
    u8 recharging;              /* +0x420 the shield, after its warning */
    u8 unk_421[3];
    s32 engineSound;            /* +0x424 -1 none */
    f32 sinceTouch;             /* +0x428 seconds */
    ObjId rammed;               /* +0x42c the object hit last, 0xffff none */
    u32 scenery;                /* +0x430 the static object hit last, 0xffff none */
    f32 effects[8];             /* +0x434 of the craft type (ai/craft_types.c) */
} CraftObj;                     /* 0x454 */
RE_LAYOUT32(CraftObj, 0x454);
RE_CHECK_LAYOUT32(offsetof(CraftObj, floorNormal) == 0x120, "CraftObj");
RE_CHECK_LAYOUT32(offsetof(CraftObj, lights) == 0x178, "CraftObj");
RE_CHECK_LAYOUT32(offsetof(CraftObj, id) == 0x2f8, "CraftObj");
RE_CHECK_LAYOUT32(offsetof(CraftObj, zoneActor) == 0x330, "CraftObj");
RE_CHECK_LAYOUT32(offsetof(CraftObj, grip) == 0x380, "CraftObj");
RE_CHECK_LAYOUT32(offsetof(CraftObj, scenery) == 0x430, "CraftObj");

typedef struct CraftVars {
    HalVec3 move;               /* +0x00 of this frame, like the next three */
    HalVec3 turn;               /* +0x0c */
    HalVec3 stick;              /* +0x18 the turn the player asks for */
    f32 throttle;               /* +0x24 */
    HalVec3 mount[4];           /* +0x28 */
    f32 mountWeight[4];         /* +0x58 */
    s32 numMounts;              /* +0x68 */
    CraftObj* obj;          /* +0x6c */
    f32 minSpeed;                 /* the lowest speed */
    f32 maxSpeed;                 /* the highest */
    f32 cruiseSpeed;                 /* without throttle */
    f32 unk_7C;
    f32 coastGrip;
    f32 throttleGrip;
    f32 accelStep;
    f32 coastStep;
    f32 brakeStep;
    f32 yawRate;
    f32 minPitch;
    f32 maxPitch;
    f32 pitchRate;
    f32 unk_A4;
    f32 pitchDeadAngle;
    f32 invertedPitchGain;
    f32 minRoll;
    f32 maxRoll;
    f32 rollRate;
    f32 unk_BC;
    f32 rollDeadAngle;
    f32 rollAgainstGain;
    f32 yawAgainstGain;
    f32 steepPitch;
    f32 maxBank;
    f32 minBank;
    f32 bankSpeed;
    f32 turretLimit;
    f32 turretSpeed;
    f32 refireDelay;
    u16 maxAmmo;                 /* +0xe8 the most ammunition */
    u16 unk_EA;
    f32 maxShield;                 /* the full shield */
    f32 shieldRegen;                 /* what it gains in a second */
    f32 hoverHeight;                 /* the height it rides at */
    f32 minHeight;
    f32 nearGroundHeight;
    f32 unk_100;
    f32 hoverSpring;
    f32 hoverDamping;
    f32 deadTime;                /* +0x10c seconds a dead craft still has */
    s32 secondaryType;                /* SECONDARY_ */
    s32 unk_114;
    s32 craftType;                   /* +0x118 CRAFT_ */
    void (__fastcall* tune)(struct CraftVars* cv); /* +0x11c a CraftTuning_ function */
    u32 statusFlags;                /* +0x120 CRAFTST_ */
} CraftVars;                    /* 0x124 */
RE_LAYOUT32(CraftVars, 0x124);
RE_CHECK_LAYOUT32(offsetof(CraftVars, statusFlags) == 0x120, "CraftVars");

void __fastcall CraftTuning_Unused(CraftVars* cv);
void __fastcall CraftTuning_Stap(CraftVars* cv);
void __fastcall CraftTuning_Gian(CraftVars* cv);
void __fastcall CraftTuning_GianOutside(CraftVars* cv);
void __fastcall CraftTuning_Flash(CraftVars* cv);
void __fastcall CraftTuning_FlashOutside(CraftVars* cv);
void __fastcall CraftTuning_Naboo(CraftVars* cv);
void __fastcall CraftTuning_Gunboat(CraftVars* cv);
void __fastcall CraftTuning_Cruiser(CraftVars* cv);
void __fastcall CraftTuning_Bomber(CraftVars* cv);
void __fastcall CraftTuning_Aat(CraftVars* cv);
void __fastcall CraftTuning_Swamp(CraftVars* cv);
void __fastcall CraftTuning_Royal(CraftVars* cv);
void __fastcall CraftTuning_Infiltrator(CraftVars* cv);
