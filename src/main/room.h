// Levels made of rooms joined by portals (levels 1, 15, 18 and 21).
// ghidra: 79
#pragma once
#include "hal/hal.h"
#include "main/gameloop.h"
#include "main/model.h"
#include "main/object.h"

enum { MAX_ROOMS = 0x900, ROOM_OBJECTS = 0x400, NO_ROOM = 0xffff };

// "wrld". The rooms are in units of 10 with z up, see Room_FrameToMatrix.
typedef struct RoomHeader {
    u32 unk_00;
    u32 numNormals;             // +04
    u32 numSurfaces;            // +08
    u32 texCoords;              // +0c where they start in "pnts", in 2 bytes
    u32 unk_10;
    u16 numRooms;               // +14
    u16 unk_16;                 // +16
    u8  unk_18[0x24];
    f32 unk_3c;
    HalVec3 origin;             // +40
} RoomHeader;

// "sect"
typedef struct RoomDef {
    u8  unk_00;
    u8  flags;                  // +01 ROOMF_
    u16 firstSurface;           // +02
    u8  numSurfaces;            // +04
    u8  colour[3];              // +05
    u8  unk_08[6];
    u16 firstVert;              // +0e
    u16 firstPortal;            // +10 in "plst", 0xffff = none
    u16 points;                 // +12 where its points start in "pnts"
    u16 numPoints;              // +14 bits 0-12; bit 15 is bit 16 of points
    s16 min[3];                 // +16 in 1/256
    s16 max[3];                 // +1c
    s16 radius;                 // +22 in 1/256
    s16 centre[3];              // +24
    s16 boxMin[3];              // +2a in 1/256, x z y, for static actors
    s16 light[3];               // +30 with ROOMF_UNK_4: where the light of a craft comes from
    s16 boxMax[3];              // +36
    u8  unk_3c[4];
} RoomDef;                      // 0x40
_Static_assert(sizeof(RoomDef) == 0x40, "RoomDef");

enum { ROOMF_SKY = 2, ROOMF_UNK_4 = 4, ROOMF_LIT = 8, ROOMF_BOX = 0x10 /* nothing to hit inside min..max */ };

// "esrf"
typedef struct RoomSurface {
    u8  unk_00[4];
    u16 normal;                 // +04 bits 0-13; bits 14-15 are bits 8-9 of pointOffset
    u8  pointSlot;              // +06 in the point cache, 0xff = none
    u8  pointOffset;            // +07
} RoomSurface;

// "port"; more vertex indices follow, the last with 0x8000.
typedef struct RoomPortal {
    u16 flags;                  // +00 1 = open
    u16 normal;                 // +02
    s16 dist;                   // +04
    u16 verts[1];               // +06
} RoomPortal;

// "plst": the portals of a room. Bits 0-15: portal, 16-27: the room behind it.
enum { PLST_CLOSED = 0x30000000, PLST_FLIP = 0x40000000, PLST_LAST = 0x80000000 };

typedef struct PvsCache {
    u8   packed[0x80];          // +000
    u16  numSlots;              // +080 up to 20
    u16  rowSize;               // +082
    s32  res;                   // +084 "pvsd"
    u16  clock;                 // +088
    u16* P32 offsets;               // +08c "pvsl"
    u8* P32  rows;                  // +090
    u32  used;                  // +094
    u16  stamps[20];            // +098
    u16  slotRoom[20];          // +0c0
    u8   roomSlot[MAX_ROOMS];   // +0e8
} PvsCache;                     // 0x9e8
_Static_assert(sizeof(PvsCache) == 0x9e8, "PvsCache");

typedef struct RoomCache {
    u8  built[0x120];           // +0000 a bit for each room
    u8  visible[0x120];         // +0120
    u16 rowSize;                // +0240
    u16 lastDrawn[MAX_ROOMS];   // +0242
    u16 clock;                  // +1442
    s16 cursor;                 // +1444
    u32 unk_1448;
    s32 pointsRes;              // +144c "pnts"
    s32 surfaceRes;             // +1450 "gsrf"
    u8  unk_1454;
} RoomCache;                    // 0x1458
_Static_assert(sizeof(RoomCache) == 0x1458, "RoomCache");

typedef struct RoomLevel {
    RoomHeader* P32  header;        // +0000
    s16        (* P32 verts)[4];     // +0004 "vert" in 1/256
    s16        (* P32 normals)[3];   // +0008 "norm"
    RoomSurface* P32 surfaces;      // +000c
    RoomDef* P32     rooms;         // +0010
    u16* P32         portals;       // +0014
    u32* P32         portalList;    // +0018
    s16* P32         normalDist;    // +001c where the camera is along each normal, 0 = not known
    void* P32        unk_20;
    u32          unk_24;
    HalNode      node;          // +0028
    HalNodeData  data;          // +0038 the objects of the visible rooms
    HalObject* P32   objects;       // +006c [ROOM_OBJECTS]
    u32          unk_70;
    void* P32        unk_74;
    u32          unk_78;
    u16          roomObject[MAX_ROOMS]; // +007c 0xffff = none
    u32          usedObjects[ROOM_OBJECTS / 32]; // +127c
    PvsCache* P32    pvs;           // +12fc
    RoomCache* P32   cache;         // +1300
    u8           light[3];      // +1304
    u8           unk_1307;
    u8           brightness;    // +1308
    u8           colour[3];     // +1309 light by brightness
    u16          currentRoom;   // +130c
    u16          freeObjects;   // +130e
    f32          unk_1310;
    s16        (* P32 roomVerts[MAX_ROOMS])[4]; // +1314 the different ones
    u16* P32         roomRemap[MAX_ROOMS]; // +3714 from the point of a room to these
    u16          roomNumVerts[MAX_ROOMS]; // +5b14
} RoomLevel;
_Static_assert(sizeof(RoomLevel) == 0x6d14, "RoomLevel");

// The area of the screen that a room is seen in, -1 to 1.
typedef struct RoomRect {
    f32 minX, maxX, minY, maxY;
} RoomRect;

void __fastcall Room_GetColour(u16 room, u8* rgb);
void __fastcall Room_Load(u32 level);
void __fastcall Room_SetStart(const ObjFrame* frame);
void __cdecl Room_Free(void);
const u8* __fastcall Room_GetVisible(u32 room);
void __cdecl Room_StreamStep(void);
s16 __fastcall Room_Find(const HalVec3* pos, u16 room);
u8 __fastcall Room_Contains(const HalVec3* pos, u32 room);
u8 __fastcall Room_InstVisible(ModelInst* inst, const HalVec3* pos, f32 radius);
u8 __fastcall Room_InstVisibleMoving(u32 unused, ModelInst* inst, const HalVec3* pos, f32 radius);
HalNode* __fastcall Room_Draw(DrawView* view);
u16* __fastcall RoomSurface_GetPoints(const RoomSurface* surface);

// room_cache.c
PvsCache* __fastcall PvsCache_Create(RoomLevel* level, u8 number, u16 slots);
void __fastcall PvsCache_Unload(PvsCache* cache);
u8* __fastcall PvsCache_Get(RoomLevel* level, PvsCache* cache, u16 room);
void __fastcall PvsCache_Unpack(const u8* in, u8* out, u8* end);
void __fastcall Rle_Unpack(u8* out, const u8* in, s32 size);
void __fastcall PointCache_Create(u32 size);
u16* __fastcall PointCache_Get(void* cache, u32 room);
