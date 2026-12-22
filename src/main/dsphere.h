// The sphere objects ("dsphere").
// ghidra: 101
#pragma once
#include "main/object.h"

typedef struct DsphereHit {
    f32 time;               // negative: free
    u32 id;
    u32 unk_08;
    u32 unk_0c, unk_10;
} DsphereHit;               // 0x14

typedef struct DsphereParams {
    u16 unk_00;             // 0xffff
    u8 unk_02[0x1a];
    ObjId parent;           // +1c
    u32 arg;                // +20
} DsphereParams;            // 0x24

void __fastcall Dsphere_AddHit(u32 id);
void __cdecl Dsphere_Init(void);
ObjId __thiscall Dsphere_Create(ObjId parent, u32 arg);
void __fastcall Dsphere_SetPos(ObjId id, const HalVec3* pos);
void __fastcall Dsphere_SetFlag8(ObjId id);
void __fastcall Dsphere_SetFlag10(ObjId id);
void __fastcall Dsphere_SetUnkEC(ObjId id, u16 value);
u8 __fastcall Dsphere_IsState2Or3(ObjId id);
void __thiscall Dsphere_SetValue(ObjId id, u32 value);
