// A sphere, or a point, moved through the level: against its rooms or the ground, fixed things and objects.
// ghidra: 113
#pragma once
#include "main/collide.h"
#include "main/room.h"

// What to test (World_Sweep). The other bits go to the test of the rooms or the ground.
enum {
    SWEEP_LEVEL     = 0x20,
    SWEEP_FIXED     = 0x40,
    SWEEP_OBJECTS   = 0x80,
    SWEEP_UNK_100   = 0x100,
    SWEEP_UNK_200   = 0x200
};

// A surface that a line through the rooms meets, nearest first. In the units and axes of the rooms.
typedef struct RoomHit {
    u32     flags;              // +00 ROOMHIT_
    u32     unk_04;
    const RoomSurface* P32 surface; // +08 NULL of a portal
    s32     link;               // +0c an entry of "plst"; bits 16-27: the room behind the portal
    HalVec3 normal;             // +10
    f32     dist;               // +1c
    u8      used;               // +20
    u8      unk_21[3];
    HalVec3 pos;                // +24
    const RoomDef* P32 room;    // +30 not set of a portal
} RoomHit;                      // 0x34
_Static_assert(sizeof(RoomHit) == 0x34, "RoomHit");

enum { ROOMHIT_UNK_1 = 1, ROOMHIT_PORTAL = 0x20 };

u8 __fastcall World_SweepObjects(u16 room, ObjId skip, const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out);
u8 __fastcall World_CrushObjects(u16 room, ObjId id, const HalVec3* pos, f32 radius);
u8 __fastcall World_SweepRooms(u16 room, const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out, u32 flags);
u8 __fastcall World_TrackRoom(u16 room, const HalVec3* from, HalVec3* to, u16* roomOut, f32 radius, HalVec3* normal, u32 flags);
u8 __fastcall World_HitRoom(u16 room, const HalVec3* pos, const HalVec3* delta, CollideHit* out, u32 flags);
u8 __fastcall World_Sweep(u16 room, ObjId skip, const HalVec3* pos, const HalVec3* delta, f32 radius, CollideHit* out, u32 flags);
