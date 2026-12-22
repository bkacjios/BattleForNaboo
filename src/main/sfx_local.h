// Parameters and variables of the effect objects.
// ghidra: 100
#pragma once
#include "main/particle.h"

// Where an expanding effect sits: its frame and the scale of each axis.
typedef struct SfxTransform {
    ObjFrame frame;
    HalVec3 scale;          // +24
} SfxTransform;             // 0x30

typedef struct ShockwaveParams {
    const SfxTransform* transform;
    const u8* color;        // NULL: white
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
    const HalVec3* pos;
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
    const HalVec3* scale;
    const HalVec3* pos;
    const u8* color;        // +08 type 3 only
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
    const HalVec3* pos;
    const HalVec3* vel;
    f32 smokeLife;          // negative: the other kind of smoke
    f32 smokeRate;
    f32 size;
    u16 room;
} DebrisParams;

typedef struct DebrisFx {
    ObjBody body;           // frame and velocity
    u8* inst;               // +30 model, or NULL: smoke only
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
    u8 unk_1c[0xc];
} TerrainHit;

typedef struct WaterSprayFx {
    ObjBody body;
    u8* inst;               // +30 "wtrspray"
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
    void* next;             // link in FxView.instances
    u32 unk_04, unk_08;
    HalObject** unk_0c;     // &object
    HalObject* object;
    HalMatrix matrix;       // +14
    HalObject obj;          // +44
} FxLink;                   // 0x94

// The textured primitive of a glow.
typedef struct GlowPrim {
    void* next;
    u16 material;           // +04
    u16 unk_06;             // 0x80
    f32 size0, size1;       // +08
    u8 color[4];            // +10
    const u8* uv;           // +14
    const u8* unk_18;
    u16 unk_1c, unk_1e;     // 4, 4
    f32 unk_20, unk_24;     // +20
    u8 unk_28[0x38];
} GlowPrim;                 // 0x60

typedef struct GlowParams {
    const ObjBody* body;
    const u8* color;        // +04 or NULL: from the room's light
    HalVec3 scale;          // +08
    f32 seconds;            // +14
    f32 unk_18;             // +18
    f32 size;               // +1c
    u16 room;               // +20 0xffff: none
    u16 flags;              // +22 low four bits: the kind
    const HalVec3* accel;   // +24
    const u8* ramp;         // +28 64 RGBA colours, the last first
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
    const u8* ramp;         // +14c
    u8 light;               // +150
    u8 flags;               // +151 0x10: add a fading tint, 0x20: no gravity, 0x40: change the material when drawn
} GlowFx;                   // 0x154

// Creation data of the handler at 0x4d8e10.
typedef struct JetParams {
    const ObjBody* body;
    u32 unk_04;             // 0
    const void* unk_08;     // 0x532aac
    u32 unk_0c;             // 0
    f32 unk_10, unk_14;
    f32 unk_18, unk_1c;
    f32 unk_20;             // -0.5
    f32 rate;               // +24 1 / seconds
    u32 unk_28;
    f32 unk_2c;             // 0.3
    u32 owner;              // +30
    u32 unk_34;             // 0
    u8 unk_38;              // 0
    u8 unk_39[3];
} JetParams;                // 0x3c
