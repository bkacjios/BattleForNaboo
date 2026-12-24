// What a destroyed scenery object leaves behind: explosions, debris, smoke and the other effects its level record
// asks for.
// ghidra: 107
#pragma once
#include "main/object.h"

// The level records of the two kinds of destructible objects. The head is a LevelActor.
typedef struct WreckDef {           // blows up where it stood
    u8 actor[0x68];                 // LevelActor
    f32 delay;                      // +68 seconds until it takes its damage
    u32 explode;                    // +6c
    f32 explosionSize;              // +70 0: from the scale
    u32 pair;                       // +74
    f32 pairSize, pairSize2;        // +78
    u32 cluster;                    // +80
    f32 clusterSize;                // +84
    s32 clusterMin, clusterMax;     // +88
    u32 flash;                      // +90
    u32 flashOnGround;              // +94
    u32 flashKind;                  // +98 2: a glow instead
    f32 flashScale;                 // +9c
    f32 flashSeconds;               // +a0
    u32 debris;                     // +a4
    u32 debrisKind;                 // +a8
    s32 debrisCount;                // +ac
    f32 debrisLow, debrisHigh;      // +b0
    f32 debrisLife;                 // +b8
} WreckDef;
RE_LAYOUT(WreckDef, 0xbc);

typedef struct RuinDef {            // leaves smoke, fire and water behind
    u8 actor[0x68];                 // LevelActor
    f32 delay;                      // +68
    u32 owner;                      // +6c level id of the object the effects follow, 0xffff: none
    u32 unk_70;
    u32 smoke;                      // +74
    f32 smokeSize;                  // +78 0: from the scale (so are the other sizes)
    f32 smokeAmount;                // +7c
    f32 smokeSeconds;               // +80
    f32 smokeLimit;                 // +84
    u32 fire;                       // +88
    f32 fireSize;                   // +8c
    f32 fireA, fireB, fireC;        // +90
    u32 craftSmoke;                 // +9c
    f32 craftSmokeSize;             // +a0
    f32 craftSmokeRate;             // +a4
    f32 craftSmokeLife;             // +a8
    u32 splash;                     // +ac
    f32 splashStart;                // +b0
    f32 splashHeight;               // +b4
    f32 splashSeconds;              // +b8
    u32 puff;                       // +bc
    f32 puffSize;                   // +c0
    s32 puffColor[4];               // +c4 -1: the glow colour
    u32 dust;                       // +d4
    f32 dustRise;                   // +d8
} RuinDef;
RE_LAYOUT(RuinDef, 0xdc);

typedef struct VapourParams {
    u32 color;                      // RGBA
    f32 size;
    f32 grow;                       // of the size, per second
    f32 gravity;
    const HalVec3* pos;
    ObjId owner;                    // the puff moves with this object, or 0xffff
    const HalVec3* velocity;        // or NULL
} VapourParams;                     // 0x1c
RE_LAYOUT32(VapourParams, 0x1c);

void __fastcall Wreck_Sound(const HalVec3* pos);
void __fastcall Wreck_PlayAt(const HalVec3* pos, u32 sound);
void __fastcall Wreck_Cluster(const HalVec3* pos, s32 min, f32 radius, s32 max, f32 size, f32 size2);
void __fastcall Wreck_Explode(GameObj* obj, void* mem);
s32 __fastcall Wreck_Handler(GameObj* obj, s32 msg, void* data);
void __fastcall Ruin_Effects(GameObj* obj, void* mem);
s32 __fastcall Ruin_Handler(GameObj* obj, s32 msg, void* data);
ObjId __fastcall Vapour_Spawn(const HalVec3* pos, const u32* color, f32 size, f32 gravity, f32 grow, ObjId owner,
                            const HalVec3* velocity);
s32 __fastcall Vapour_Handler(GameObj* obj, s32 msg, void* data);
s32 __fastcall PowerUp_Handler(GameObj* obj, s32 msg, void* data);
