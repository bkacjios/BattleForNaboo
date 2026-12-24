// Dynamic lights: the lights of one frame (LightSet), the glowing entries that feed them, and the lighting of models.
// ghidra: 104
#pragma once
#include "hal/hal.h"
#include "main/object.h"
#include "main/model.h"
#include "main/room.h"
#include "world/l3d.h"

enum {
    LIGHTSET_RECORDS = 32,  // lights added in a frame
    LIGHTSET_NEAR    = 6,   // of them in view
    LIGHTSET_COPIES  = 30,  // handed to models
    LIGHTSET_ENTRIES = 32
};

// LightEntry.flags
enum {
    LIGHTE_USED   = 0x01,
    LIGHTE_ANIM   = 0x02,   // the colour runs through a palette
    LIGHTE_LOOP   = 0x04,
    LIGHTE_OWNED  = 0x08,   // removed by its owner (LightSet_RemoveOwned), does not follow it
    LIGHTE_ONCE   = 0x10    // lasts one frame
};

typedef struct LightState {
    u8 culled;              // +00 not in view this frame
    u8 mark;
    u8 unk_02;              // 0 when culled
    u8 unk_03;
} LightState;
RE_LAYOUT(LightState, 4);

// A light added for this frame.
typedef struct LightRecord {
    LightState* state;      // +00
    f32 range;              // +04
    HalVec3 pos;            // +08
    u8 rgb[3];              // +14
    u8 pad_17;
    f32 ground;             // +18 scale of the range on the ground
} LightRecord;              // 0x1c
RE_LAYOUT32(LightRecord, 0x1c);

typedef struct LightEntry {
    u32 flags;              // +00 LIGHTE_
    HalVec3 pos;            // +04
    f32 range;              // +10
    u32 owner;              // +14 object followed, 0xffff = none
    LightState state;       // +18
    union {
        u8 rgb[4];
        const u8* palette;  // LIGHTE_ANIM: RGBA per frame
    } colour;               // +1c
    u8 first;               // +20 frame the loop starts at
    u8 end;                 // +21
    u8 pad_22[2];
    f32 speed;              // +24 frames per second
    f32 frame;              // +28
    f32 ground;             // +2c
    f32 bright;             // +30
    struct LightEntry* next; // +34
    struct LightEntry* prev; // +38
} LightEntry;               // 0x3c
RE_CHECK_LAYOUT32(sizeof(LightEntry) == 0x3c, "LightEntry");

// What the terrain is given for a light.
typedef struct GroundLight {
    HalVec3 pos;
    f32 radius;             // +0c
    u8 rgb[3];              // +10
    u8 pad_13;
} GroundLight;              // 0x14
RE_LAYOUT(GroundLight, 0x14);

typedef struct LightSet {
    s16 count;              // +000 records
    u16 numNear;            // +002
    LightRecord records[LIGHTSET_RECORDS]; // +004
    HalLight sentinel;      // +384 its next: the lights in view
    HalLight ambient;       // +3c8
    HalLight sun;           // +40c
    HalLight near[LIGHTSET_NEAR + 1];      // +450 the last is never used
    HalLight copies[LIGHTSET_COPIES];      // +62c
    u32 numCopies;          // +e24
    GroundLight ground[20]; // +e28
    u8 unk_fb8[8];
    u16 unk_fc0;            // +fc0
    u8 unk_fc2[6];
    LightEntry entries[LIGHTSET_ENTRIES];  // +fc8
    u32 numEntries;         // +1748
    LightEntry* used;       // +174c
    LightEntry* freeList;   // +1750
    HalLight* more;         // +1754 the fifth light in view
} LightSet;                 // 0x1758
RE_CHECK_LAYOUT32(sizeof(LightSet) == 0x1758, "LightSet");
RE_CHECK_LAYOUT32(__builtin_offsetof(LightSet, near) == 0x450, "LightSet");
RE_CHECK_LAYOUT32(__builtin_offsetof(LightSet, copies) == 0x62c, "LightSet");
RE_CHECK_LAYOUT32(__builtin_offsetof(LightSet, entries) == 0xfc8, "LightSet");

// What LightSet_Update knows about a record.
typedef struct LightSeen {
    f32 dist2;
    s8 index;               // +4
    u8 inView;              // +5
    u8 unk_06;
    u8 pad_07;
} LightSeen;

LightSet* __cdecl LightSet_Create(void);
HalLight* __fastcall LightSet_Update(LightSet* set, const ModelView* view);
void __fastcall LightSet_Add(LightSet* set, LightState* state, const HalVec3* pos, f32 range, const u8* rgb, f32 ground);
u8 __fastcall LightSet_Touches(const RoomDef* room);
u8 __fastcall LightRecord_InView(const LightRecord* r, LightSeen* seen, const ModelView* view);
LightEntry* __cdecl LightSet_AllocEntry(void);
u8 __fastcall LightSet_AddSteady(const HalVec3* pos, const u32* rgb, f32 range, u32 owner, u32 flags, f32 ground);
u8 __fastcall LightSet_AddAttached(const HalVec3* pos, const u32* rgb, f32 range, u32 owner, u32 flags, f32 ground);
u8 __fastcall LightSet_AddFlicker(const HalVec3* pos, u32 kind, f32 range, f32 speed, u32 owner, u32 flags,
                                  f32 ground);
u8 __fastcall LightSet_AddBlast(const HalVec3* pos, u32 kind, f32 range, f32 speed, u32 flags, f32 ground);
u8 __fastcall LightSet_AddFlash(const HalVec3* pos, u32 flags, f32 range, f32 speed, f32 ground);
void __fastcall LightSet_Remove(LightEntry* e);
void __fastcall LightSet_RemoveOwned(u32 owner);
void __stdcall LightSet_Animate(f32 dt);
void __fastcall Light_RoomColour(const RoomDef* room, u8* rgb, const HalVec3* pos);
u8 __fastcall Model_UpdateColour(ModelInst* inst, u8* rgb, f32 dt, const HalVec3* pos, LevelActor* actor);
void __fastcall Model_SetLit(ModelInst* inst, u8 lit);
u8 __fastcall Model_AttachLights(ModelInst* inst);
u8 __fastcall Model_UpdateLights(ModelInst* inst, u8 force);
void __stdcall Craft_UpdateLighting(f32 dt);
