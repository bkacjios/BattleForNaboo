// The sphere objects ("dsphere").
// ghidra: 101
#pragma once
#include "main/object.h"
#include "weapons/shot.h"

// A sound of the fireworks show, started when its time comes and faded across the speakers.
typedef struct DsphereDef {
    f32 time;
    u32 sound;              // +04 index into the sound table
    f32 seconds;            // +08
    u8 pan[2];              // +0c at the start and at the end
    u8 surround[2];         // +0e
    u8 volume;              // +10
    u8 doppler;             // +11 in 1/128
    u16 unk_12;
} DsphereDef;               // 0x14
RE_LAYOUT(DsphereDef, 0x14);

typedef struct DsphereHit {
    f32 time;               // negative: free
    const DsphereDef* def;
    u32 voice;              // +08 0xffffffff: not started
    f32 pan, surround;      // +0c
} DsphereHit;               // 0x14
RE_LAYOUT32(DsphereHit, 0x14);
RE_VAR(0x005597D0, DsphereHit [6], g_SlotTimes);

typedef struct DsphereParams {
    u16 unk_00;             // 0xffff
    u8 unk_02[0x1a];
    ObjId parent;           // +1c
    u32 arg;                // +20
} DsphereParams;            // 0x24

void __fastcall Dsphere_AddHit(const DsphereDef* def);
void __cdecl Dsphere_Init(void);
ObjId __thiscall Dsphere_Create(ObjId parent, u32 arg);
void __fastcall Dsphere_SetPos(ObjId id, const HalVec3* pos);
void __fastcall Dsphere_SetFlag8(ObjId id);
void __fastcall Dsphere_SetFlag10(ObjId id);
void __fastcall Dsphere_SetUnkEC(ObjId id, u16 value);
u8 __fastcall Dsphere_IsState2Or3(ObjId id);
void __thiscall Dsphere_SetValue(ObjId id, u32 value);
void __fastcall Dsphere_UpdateSounds(f32 dt);
s32 __fastcall Dsphere_Handler(GameObj* obj, s32 msg, void* data);
u8 __fastcall Dsphere_AddRipple(u8* slots, const HalVec3* center, f32 radius, const DamageMsg* damage);
u8 __fastcall Dsphere_UpdateRipples(u8* slots, const f32* dt);
void __fastcall Dsphere_DrawRipples(u8* slots, const HalVec3* pos, void* view);
