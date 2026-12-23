// Laser bolts. Their handler, what they hit, homing and drawing.
// ghidra: 112
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"
#include "weapons/shot.h"

enum {
    LASERF_HOMING  = 0x01,      /* set for types 1, 2 and 4 */
    LASERF_HIT     = 0x20,      /* will hit: an object or the level */
    LASERF_HIT_3   = 0x40,      /* will hit something of kind 3 */
    LASERF_SCENERY = 0x80,
};

// The variables of a laser object, also its frame.
typedef struct LaserVars {
    ObjBody body;               /* +0x00 pos is the front end */
    f32 length;                 /* +0x30 grows from 0 */
    f32 maxLength;              /* +0x34 */
    f32 width;                  /* +0x38 */
    f32 speed;                  /* +0x3c */
    f32 life;                   /* +0x40 seconds until it fades or hits */
    u32 ownerId;                /* +0x44 */
    u32 damage;                 /* +0x48 */
    u16 slot;                   /* +0x4c of the drawing data, 0xffff = none */
    u16 room;                   /* +0x4e */
    s16 alpha;                  /* +0x50 */
    u8 flags;                   /* +0x52 LASERF_ */
    u8 type;                    /* +0x53 */
    u16 sceneryId;              /* +0x54 */
    u16 unk_56;
    u32 targetId;               /* +0x58 homing, 0xffff = none */
    HalVec3 firstFwd;           /* +0x5c */
    f32 homeCos;                /* +0x68 */
    f32 turnRate;               /* +0x6c limit of the angle turned */
    f32 soundScale;             /* +0x70 of the squared distance */
    u8 loopSlot;                /* +0x74 0xff = no sound */
    u8 unk_75[3];
} LaserVars;                    /* 0x78 */

// Data of MSG_UPDATE as a laser reads it.
typedef struct LaserUpdate {
    f32 seconds;
    const HalVec3* P32 listener;    /* +0x04 */
} LaserUpdate;

// Data of the message 8, as far as a laser reads it.
typedef struct LaserModifyMsg {
    u16 kind;                   /* 0: home on the target */
    u16 pad_02;
    u32 targetId;               /* +0x04 */
    u32 unk_08, unk_0c;
    f32 turnRate;               /* +0x10 */
    f32 coneDeg;                /* +0x14 */
} LaserModifyMsg;

// The drawing data of one bolt, one of 32 records at the start of DebrisState.
typedef struct LaserMesh {
    void* P32 next;                 /* +0x00 in the view's list */
    u8 unk_04[0x10];
    HalMatrix matrix;           /* +0x14 */
    u8 unk_44[0xc];
    u32 flags;                  /* +0x50 1: translucent */
    u8 unk_54[7];
    u8 alpha;                   /* +0x5b */
    u8 unk_5c[0x98];
    s16 vertex[6][4];           /* +0xf4 front, middle and tail pairs, in 1/256 from the front */
} LaserMesh;                    /* 0x124 */

void __fastcall Laser_Impact(GameObj* obj, const ShotHit* hit, f32 dt);
// ghidra: off
void __thiscall Laser_Home(LaserVars* v, f32 dt);
// ghidra: on
void __fastcall Debris_Draw(ModelView* view, LaserVars* v, u8 link);
s32 __fastcall Laser_Handler(GameObj* obj, s32 msg, void* data);
