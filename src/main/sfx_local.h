// Parameters and variables of the effect objects.
// ghidra: 100
#pragma once
#include "main/model.h"
#include "main/particle.h"

// Where an expanding effect sits: its frame and the scale of each axis.
typedef struct SfxTransform {
    ObjFrame frame;
    HalVec3 scale;          // +24
} SfxTransform;             // 0x30

typedef struct ShockwaveParams {
    const SfxTransform* P32 transform;
    const u8* P32 color;        // NULL: white
    u32 type;               // low byte: model; 0x8000: swells and shrinks
    f32 startSize;
    f32 endSize;
    f32 duration;
} ShockwaveParams;

typedef struct ShockwaveFx {
    FxInst inst;
    SfxTransform transform; // +a4
    u8 color[4];            // +d4
    u32 type;               // +d8
    f32 startSize;          // +dc
    f32 grow;               // +e0
    f32 life;               // +e4 1 to 0
    f32 rate;               // +e8
    f32 spin;               // +ec degrees per second
    f32 angle;              // +f0
} ShockwaveFx;              // 0xf4

typedef struct SpriteParams {
    const HalVec3* P32 pos;
    f32 startSize;
    f32 endSize;
    f32 rate;               // 1 / seconds
    f32 aspect;
    f32 widthScale;
    f32 heightScale;
    f32 approach;           // how fast it moves toward the eye
    f32 fadeStart;          // share of its life after which it fades
    u32 unk_24;
} SpriteParams;

typedef struct SpriteFx {
    HalSprite sprite;
    HalVec3 pos;            // +2c
    f32 startSize;          // +38
    f32 rate;               // +3c
    f32 aspect;             // +40
    f32 widthScale;         // +44
    f32 heightScale;        // +48
    f32 approach;           // +4c
    f32 grow;               // +50
    f32 width;              // +54
    f32 height;             // +58
    f32 t;                  // +5c 0 to 1
    f32 fadeStart;          // +60
} SpriteFx;                 // 0x64

typedef struct WreckSmokeParams {
    f32 spread;
    f32 size;
    ObjId wreck;
} WreckSmokeParams;

// The object drawn is a sprite; the first words of the unused instance header hold its world position.
typedef struct WreckSmoke {
    HalVec3 pos;
    f32 frame;              // +0c
    u8 unk_10[0x94];        // +10 rest of the FxInst at +0
    HalSprite sprite;       // +a4
    f32 t;                  // +d0 seconds since it rose
    f32 alpha;              // +d4
    f32 size;               // +d8
    f32 curSize;            // +dc
    f32 grow;               // +e0
    f32 spread;             // +e4
    HalVec3 point;          // +e8 on the wreck, in its frame
    ObjId wreck;            // +f4
} WreckSmoke;               // 0xf8

// Creation data of the water spray handler.
typedef struct SplashParams {
    const HalVec3* P32 scale;
    const HalVec3* P32 pos;
    const u8* P32 color;        // +08 type 3 only
    f32 grow;               // +0c
    f32 rate;               // +10 1 / seconds
    u32 unk_14;
    f32 spin;               // +18 types 2 and 3: height of the arc
    u32 owner;              // +1c object followed by type 0
    u16 type;               // +20
} SplashParams;

typedef struct TrailParams {
    ObjId obj;
    s16 count;
    s32 unk_08;             // -1
    u32 a, b, c;
    u8 d, e;
} TrailParams;

typedef struct DebrisParams {
    const HalVec3* P32 pos;
    const HalVec3* P32 vel;
    f32 smokeLife;          // negative: the other kind of smoke
    f32 smokeRate;
    f32 size;
    u16 room;
} DebrisParams;

typedef struct DebrisFx {
    ObjBody body;           // frame and velocity
    ModelInst* P32 inst;        // +30 or NULL: smoke only
    HalVec3 axis;           // +34 of the tumbling
    f32 spin;               // +40 degrees per second
    f32 sinceBounce;        // +44
    f32 bounce;             // +48 share of the speed kept
    f32 gravity;            // +4c
    f32 drag;               // +50
    f32 life;               // +54 negative: bounces left
    f32 size;               // +58
    ObjId smoke;            // +5c
} DebrisFx;

// What the ground and room collision tests fill in.
typedef struct TerrainHit {
    u8 unk_00[0x10];
    HalVec3 normal;         // +10
    u8 unk_1c[0x18];
} TerrainHit;               // 0x34, as CollideHit: World_HitRoom fills all of it
_Static_assert(sizeof(TerrainHit) == 0x34, "TerrainHit");

typedef struct WaterSprayFx {
    ObjBody body;
    ModelInst* P32 inst;        // +30 "wtrspray"
    HalVec3 scale;          // +34
    u8 color[4];            // +40
    f32 radius;             // +44
    f32 time;               // +48 0 to 1
    f32 spin;               // +4c (type 0: phase of a wave)
    f32 angle;              // +50 (type 0: phase of a wave)
    f32 endAngle;           // +54 (type 0: base height)
    f32 width;              // +58 (type 0: strength, falling)
    f32 grow;               // +5c
    f32 rate;               // +60
    u32 owner;              // +64
    u8 type;                // +68
    u8 flashed;             // +69
} WaterSprayFx;

// The head of an effect that draws one primitive: FxInst from its link on.
typedef struct FxLink {
    void* P32 next;             // link in FxView.instances
    void* P32 unk_04;
    void* P32 unk_08;
    HalObject* P32* P32 unk_0c;     // &object
    HalObject* P32 object;
    HalMatrix matrix;       // +14
    HalObject obj;          // +44
} FxLink;                   // 0x94

// What the quads of the glows are made of.
typedef struct GlowTable {
    s16 dirs[128][4];       // [3]: two bytes, each 0, 4, 8 or 12
    s16 points[128][4];     // +400 of random length
    u8 colors[4][4];        // +800
    u16 uv[4][2];           // +810
} GlowTable;                // 0x820
_Static_assert(sizeof(GlowTable) == 0x820, "GlowTable");

// What the balls of quads are made of.
typedef struct BurstQuads {
    s16 dirs[256][4];       // [3]: 0
    u8 color[4];            // +800
    u16 uv[2];              // +804
} BurstQuads;               // 0x808
_Static_assert(sizeof(BurstQuads) == 0x808, "BurstQuads");

// The textured primitive of a glow.
typedef struct GlowPrim {
    void* P32 next;
    u16 material;           // +04
    u16 unk_06;             // 0x80
    f32 size0, size1;       // +08
    u8 color[4];            // +10
    const u8* P32 uv;           // +14
    const u8* P32 unk_18;
    u16 unk_1c, unk_1e;     // 4, 4
    f32 unk_20, unk_24;     // +20
    u8 unk_28[0x38];
} GlowPrim;                 // 0x60

typedef struct GlowParams {
    const ObjBody* P32 body;
    const u8* P32 color;        // +04 or NULL: from the room's light
    HalVec3 scale;          // +08
    f32 seconds;            // +14
    f32 unk_18;             // +18
    f32 size;               // +1c
    u16 room;               // +20 0xffff: none
    u16 flags;              // +22 low four bits: the kind
    const HalVec3* P32 accel;   // +24
    const u8* P32 ramp;         // +28 64 RGBA colours, the last first
} GlowParams;

typedef struct GlowFx {
    FxLink link;
    GlowPrim prim;          // +94
    ObjBody body;           // +f4
    HalVec3 scale;          // +124
    HalVec3 accel;          // +130
    f32 time;               // +13c 0 to 1
    f32 rate;               // +140
    f32 radius;             // +144
    u8 color[4];            // +148
    const u8* P32 ramp;         // +14c
    u8 light;               // +150
    u8 flags;               // +151 0x10: add a fading tint, 0x20: no gravity, 0x40: change the material when drawn
} GlowFx;                   // 0x154

// Creation data of the jet handler (0x4d8e10).
typedef struct JetParams {
    const ObjBody* P32 body;
    const HalVec3* P32 offset;  // +04 added to the body's position, or NULL
    const u8* P32 color;        // +08 or NULL: white
    const u8* P32 unk_0c;
    f32 spread;             // +10 the two streams' distance from the centre
    f32 length;             // +14
    f32 yaw;                // +18 degrees, one stream each way
    f32 pitch;              // +1c degrees
    f32 roll;               // +20 degrees about the side axis
    f32 rate;               // +24 1 / seconds
    f32 size;               // +28
    f32 unk_2c;             // 0.3
    u32 owner;              // +30
    f32 snap;               // +34 how far the streams move to the surface below, 0: not at all
    u8 kind;                // +38 0: both streams, 1: only the first, 2: only the second
    u8 unk_39[3];
} JetParams;                // 0x3c

typedef struct JetFx {
    ObjBody a, b;           // +00, +30 the two streams
    FxInst instA;           // +60
    FxInst instB;           // +104
    HalVec3 scale;          // +1a8
    HalVec3 grow;           // +1b4
    u8 color[4];            // +1c0
    f32 radius;             // +1c4
    f32 rate;               // +1c8
    f32 time;               // +1cc 0 to 1
    u8 kind;                // +1d0
} JetFx;                    // 0x1d4

// A ball of quads in random directions that grows and falls.
typedef struct BurstSphereParams {
    ObjBody body;
    const u8* P32 color;        // +30 or NULL: the fading ramp at 0x559ec4
    f32 radius;             // +34
    f32 startSize, endSize; // +38
    f32 gravity;            // +40
    f32 seconds;            // +44
    u16 count;              // +48 quads
    u16 room;               // +4a
} BurstSphereParams;        // 0x4c

typedef struct BurstSphereFx {
    FxLink link;
    GlowPrim prim;          // +94
    ObjBody body;           // +f4
    f32 radius;             // +124
    f32 startSize, grow;    // +128
    f32 gravity;            // +130
    f32 time;               // +134 0 to 1
    f32 rate;               // +138
    f32 cull;               // +13c
    u32 unk_140;
    u8 flags;               // +144 0x10: the colour follows the fading ramp
} BurstSphereFx;            // 0x148

// Streams of particles that leave a point and are followed by the object that fired them.
typedef struct QupaDef {
    const ObjBody* P32 body;
    u32 owner;              // +04 ObjId, 0xffff: none
    u8 color[4];            // +08
    u32 colorB;             // +0c
    f32 size;               // +10
    f32 scaleX, scaleZ, scaleY; // +14
    u16 groups;             // +20 only the low byte counts the groups
    u16 unk_22;
    f32 rate;               // +24
    HalVec3 accel;          // +28
} QupaDef;

typedef struct QupaGroup {
    u32 alive;              // bit per particle
    u32 unk_04;
    struct QupaGroup* P32 next; // +08
    void* P32 ages;             // +0c
    void* P32 velocities;       // +10
    void* P32 extra;            // +14
    s16 particles[32][4];   // +18
} QupaGroup;                // 0x118

// The first state of the streams.
typedef struct QupaTable {
    QupaGroup groups[4];
    s16 ages[4][32][4];     // +460
    s16 velocities[32][4];  // +860
    s16 extra[32][4];       // +960
    u16 uv[2];              // +a60
    u8 unk_a64[0xfc];
} QupaTable;                // 0xb60
_Static_assert(sizeof(QupaTable) == 0xb60, "QupaTable");

typedef struct QupaPrim {
    u32 type;               // 0x10a3
    u16 material;           // +04
    u16 points;             // +06
    u32 colorB, colorC;     // +08
    u8 color[4];            // +10
    const u8* P32 colors;       // +14
    const u8* P32 unk_18;
    u16 unk_1c, unk_1e;
    f32 width, height;      // +20
    QupaGroup* P32 groups;      // +28
    f32 dt;                 // +2c
    s16 accel[3];           // +30 in 1/256
} QupaPrim;

typedef struct QupaFx {
    FxLink link;
    QupaPrim prim;          // +94
    u8 unk_cc[0x28];
    ObjBody body;           // +f4
    QupaGroup groups[4];    // +124
    s16 ages[4][32][4];     // +584
    HalVec3 scale;          // +984
    f32 rate;               // +990
    f32 unk_994;            // 10
    u8 age;                 // +998 counts up once every particle is gone
    u8 count;               // +999 groups in use
    u32 owner;              // +99c
    HalVec3 localPos;       // +9a0 in the owner's frame
    HalVec3 localFwd;       // +9ac
    HalVec3 localUp;        // +9b8
    u8 unk_9c4[0xc];
} QupaFx;                   // 0x9d0

// A piece of debris with a model.
typedef struct ChunkParams {
    const HalVec3* P32 pos;
    const HalVec3* P32 vel;
    f32 unk_08;
    u32 unk_0c;
    f32 size;               // +10
    u16 room;               // +14
} ChunkParams;

typedef struct ChunkFx {
    ObjBody body;
    ModelInst* P32 inst;        // +30
    HalVec3 axis;           // +34
    f32 spin;               // +40 degrees per second
    f32 unk_44, unk_48;
    f32 gravity;            // +4c
    f32 drag;               // +50
    f32 life;               // +54
    f32 size;               // +58
} ChunkFx;

// A step of a large explosion, run after a delay. Kinds 0 to 8.
typedef struct TimedParams {
    f32 delay;
    u32 kind;               // +04
    const HalVec3* P32 pos;     // +08 each of the rest may be NULL
    const HalVec3* P32 up;      // +0c
    const HalVec3* P32 side;    // +10
    const ObjBody* P32 body;    // +14
} TimedParams;

typedef struct TimedFx {
    f32 delay;
    f32 age;                // +04 kind 8, -1 before it starts
    f32 wait;               // +08 kind 8, until the next ring
    u32 kind;               // +0c
    HalVec3 pos;            // +10
    HalVec3 up;             // +1c
    HalVec3 side;           // +28
    ObjBody body;           // +34
} TimedFx;

_Static_assert(sizeof(JetParams) == 0x3c && sizeof(JetFx) == 0x1d4, "jet");
_Static_assert(sizeof(BurstSphereParams) == 0x4c && sizeof(BurstSphereFx) == 0x148, "burst sphere");
_Static_assert(sizeof(QupaGroup) == 0x118 && __builtin_offsetof(QupaFx, body) == 0xf4, "streams");
_Static_assert(__builtin_offsetof(QupaFx, groups) == 0x124 && sizeof(QupaFx) == 0x9d0, "streams");
_Static_assert(sizeof(ChunkFx) == 0x5c && sizeof(TimedFx) == 0x64, "chunk, timed");
