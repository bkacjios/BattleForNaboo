// A line or a sphere moved through a level made of rooms, and a sphere against another sphere.
// ghidra: 138
#pragma once
#include "world/sweep.h"

// Starts a query: the surfaces and portals met from pos along dir are collected, nearest first from RoomHits_Next.
// Returns length. Every call is closed by RoomHits_Next returning NULL, or by taking g_RoomHitsDepth back.
// ghidra: off
x87_ret __fastcall RoomHits_Begin(const RoomDef* room, const HalVec3* pos, const HalVec3* dir, f32 length, f32 radius,
                                  u32 flags);
// ghidra: on
RoomHit* __cdecl RoomHits_Next(void);
const RoomDef* __fastcall RoomHits_Move(const RoomDef* room, const HalVec3* from, HalVec3* to, f32 radius);

void __fastcall Sphere_FillHit(const HalVec3* pos, const HalVec3* end, f32 radius, f32 dist, CollideHit* hit);
u8 __fastcall Sphere_SweepSphere(const HalVec3* pos, HalVec3* delta, f32 radius, const HalVec3* centre,
                                 f32 centreRadius, CollideHit* hit);
