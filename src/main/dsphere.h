// The sphere objects ("dsphere").
// ghidra: 101
#pragma once
#include "main/object.h"
#include "weapons/shot.h"

// A sound of the fireworks show, started when its time comes and faded across the speakers.
typedef struct ShowSoundDef {
    f32 time;
    u32 sound;              // +04 index into the sound table
    f32 seconds;            // +08
    u8 pan[2];              // +0c at the start and at the end
    u8 surround[2];         // +0e
    u8 volume;              // +10
    u8 doppler;             // +11 in 1/128
    u16 unk_12;
} ShowSoundDef;               // 0x14
RE_LAYOUT(ShowSoundDef, 0x14);

typedef struct ShowSound {
    f32 time;               // negative: free
    const ShowSoundDef* def;
    u32 voice;              // +08 0xffffffff: not started
    f32 pan, surround;      // +0c
} ShowSound;               // 0x14
RE_LAYOUT32(ShowSound, 0x14);
RE_VAR(0x005597D0, ShowSound [6], g_ShowSounds);

typedef struct DsphereParams {
    u16 unk_00;             // 0xffff
    u8 unk_02[0x1a];
    ObjId parent;           // +1c
    u32 arg;                // +20
} DsphereParams;            // 0x24

void __fastcall ShowSounds_Add(const ShowSoundDef* def);
void __cdecl Dsphere_Init(void);
ObjId __thiscall Dsphere_Create(ObjId parent, u32 arg);
void __fastcall Dsphere_SetPos(ObjId id, const HalVec3* pos);
void __fastcall Dsphere_Open(ObjId id);
void __fastcall Dsphere_Close(ObjId id);
void __fastcall Dsphere_SetHp(ObjId id, u16 value);
u8 __fastcall Dsphere_IsUp(ObjId id);
void __thiscall Dsphere_SetFade(ObjId id, u32 value);
void __fastcall ShowSounds_Update(f32 dt);
s32 __fastcall Dsphere_Handler(GameObj* obj, s32 msg, void* data);
u8 __fastcall Dsphere_AddRipple(u8* slots, const HalVec3* center, f32 radius, const DamageMsg* damage);
u8 __fastcall Dsphere_UpdateRipples(u8* slots, const f32* dt);
void __fastcall Dsphere_DrawRipples(u8* slots, const HalVec3* pos, void* view);
