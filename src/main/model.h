// Models: the directory of loaded models, instances, visibility, streaming and ray tests.
//
// A model package is two resources: NAME_HMT (materials and textures) and NAME_HOB (geometry). A ModelDef is one model
// of a package; a ModelInst is a placed copy with node matrices of its own and one HalObject per object of the model.
// ghidra: 73
#pragma once
#include "hal/hal.h"
#include "main/object.h"

enum {
    MODEL_NUM_LODS = 4,         // ModelDef.lods[4] is the shadow object
    MODEL_BUCKETS  = 25
};

// ModelDef.flags
enum {
    MODELF_SIMPLE   = 0x0001,   // one node and one object: instances come from the pool of small blocks
    MODELF_KEEP     = 0x0002,   // display lists are not dropped with the last instance
    MODELF_NORMALS  = 0x0400,
    MODELF_STREAMED = 0x4000,   // geometry is loaded when it is drawn
    MODELF_LOADED   = 0x8000    // streamed, and there now
};

// ModelInst.flags
enum {
    INSTF_SINGLE     = 0x0001,  // made in one block by Model_InitSimpleInst or Model_CloneSingleInst
    INSTF_NOREF      = 0x0002,
    INSTF_POOLED     = 0x0004,
    INSTF_FADE       = 0x0008,  // fades out between lodDist[3] and lodDist[4]
    INSTF_NORAY      = 0x0010,
    INSTF_KEEPSPHERE = 0x0020,
    INSTF_BIGSPHERE  = 0x0040,  // bounding sphere of twice the radius
    INSTF_COUNT_A    = 0x0080,
    INSTF_COUNT_B    = 0x0100,
    INSTF_CLONE      = 0x1000,  // has a copy of the geometry
    INSTF_SHADOW     = 0x2000,  // shows the shadow object
    INSTF_APPEARED   = 0x8000   // streamed model that has been drawn
};

// A node in a model file.
typedef struct ModelNode {
    HalNode    node;        // +00
    HalNodeData draw;       // +10
    u32        flags;       // +44 1 pivot, 2 scale, 4 rotation, 8 offset
    HalVec3    pivot;       // +48
    HalVec3    scale;       // +54
    HalQuat    rot;         // +60
    HalVec3    offset;      // +70
} ModelNode;

// The nodes of a model in one table: 1-based indices of the next, parent and first child node.
typedef struct ModelSkelNode {
    u32        links;       // next << 24 | parent << 8 | child
    ModelNode* P32 node;
} ModelSkelNode;

typedef struct ModelSkeleton {
    u16 numNodes;
    u16 numObjects;
    ModelSkelNode nodes[1];
} ModelSkeleton;

// Objects of one level of detail: for each node its objects, then a NULL.
typedef struct ModelLod {
    u16 numNodes;
    u16 numObjects;
    HalObject* P32 objects[1];
} ModelLod;

typedef struct ModelNodeName {
    char name[9];           // the list ends at name[0] == 0
    u8   node;
} ModelNodeName;

typedef struct ModelObjectName {
    HalObject* P32 object;      // the list ends at NULL
    char name[8];
} ModelObjectName;

// A named group of frames on a node; the frames follow. The list ends at name[0] == 0.
typedef struct ModelLocator {
    char name[6];
    u8   node;
    u8   count;
} ModelLocator;

// Steps through the locator groups of a model.
typedef struct ModelLocatorIter {
    char name[6];
    u16  count;
    ModelLocator* P32 next;
} ModelLocatorIter;

enum { MODELSHAPE_BOX = 0, MODELSHAPE_CYLINDER = 1 };

typedef struct ModelShape {
    u8 type;                // +00
    u8 node;                // +01 0xff ends the list
    u8 pad_02[2];
    HalVec3 min;            // +04 cylinder: centre of the bottom
    HalVec3 max;            // +10 cylinder: x = height, y = radius squared
} ModelShape;

typedef struct ModelDef {
    char   name[16];            // +00 not terminated when 16 long
    ModelNode* P32 root;            // +10
    ModelSkeleton* P32 skeleton;    // +14
    ModelLod* P32 lods[5];          // +18
    ModelNodeName* P32 nodeNames;   // +2c
    ModelObjectName* P32 objectNames; // +30 objects that are not cached or streamed
    ModelLocator* P32 locators;     // +34
    f32    radius;              // +38
    u32    unk_3c;
    void* P32  unk_40;
    u16    flags;               // +44 MODELF_
    u16    unk_46;
    u16    unk_48;
    u16    refCount;            // +4a
    u16    drawCount;           // +4c streamed: drawn since the last Stream_Update
    u8     numLods;             // +4e without the first
    u8     scrollSet;           // +4f FxScrollSet, 0 = none
    f32    drawScale;           // +50 radius for each unit of scale
    f32    sphereRadius2;       // +54
    HalVec3 sphereCentre;       // +58
    ModelShape* P32 shapes;         // +64
    union {
        u8 unk_68[0x18];
        struct {
            HalVec3 boxLow;     // +68 corners of the box round the model
            HalVec3 boxHigh;    // +74
        };
    };
} ModelDef;                     // 0x80
_Static_assert(sizeof(ModelDef) == 0x80, "ModelDef");
_Static_assert(__builtin_offsetof(ModelDef, shapes) == 0x64, "ModelDef");

typedef struct ModelInstNode {
    HalNode     node;       // +00 prev is the parent
    HalNodeData draw;       // +10
} ModelInstNode;            // 0x44
_Static_assert(sizeof(ModelInstNode) == 0x44, "ModelInstNode");

typedef struct ModelInst {
    ModelDef* P32 def;          // +00
    f32* P32   lodDist;         // +04 five squared distances
    u16    flags;           // +08 INSTF_
    u8     unk_0a;
    u8     alpha;           // +0b
    u8     lod;             // +0c
    u8     sphereSlot;      // +0d in g_ModelSpheres, 0 = none
    u16    unk_0e;              // its room
    ModelInstNode nodes[1]; // +10, then the HalObjects
} ModelInst;

// An instance with one node and its object in one block.
typedef struct ModelSimpleInst {
    ModelInst inst;
    HalObject object;       // +54
} ModelSimpleInst;          // 0xa4
_Static_assert(sizeof(ModelSimpleInst) == 0xa4, "ModelSimpleInst");

typedef struct ModelDirEntry {
    u16   next;             // in the bucket or the free list, 0xffff = end
    u16   pad_02;
    ModelDef* P32 def;
    void* P32 block;            // the package, on its first model
} ModelDirEntry;

// What a view shows: planes point inwards.
typedef struct ModelCamera {
    HalVec3 pos;            // +00
    u8  unk_0c[0x24];
    f32 planes[5][4];       // +30 the last is the viewing direction
    HalVec3 eye;            // +80 the point of the view volume
    HalVec3 corners[4];     // +8c its far corners
} ModelCamera;

typedef struct ModelView {
    HalView* P32 view;
    ModelCamera* P32 camera;    // NULL ends the views
    HalNode* P32 lists[80];
} ModelView;                // 0x148
_Static_assert(sizeof(ModelView) == 0x148, "ModelView");

// Data of message 4 (draw).
typedef struct ModelViewsMsg {
    ModelView views[2];
    f32 seconds;            // +290
} ModelViewsMsg;
RE_LAYOUT(ModelViewsMsg, 0x294);

typedef struct ModelHit {
    u32     unk_00;
    HalVec3 pos;            // +04
    HalVec3 normal;         // +10
    f32     t;              // +1c along the ray, 1 = its end
    f32     dist;           // +20
    f32     volume;         // +24 of the shape hit
    ModelNodeName* P32 part;    // +28
} ModelHit;

// model.c
void __fastcall Model_InitSystem(u16 chromeMaterial, u16 envMaterial);
void __cdecl Model_FreeAll(void);
void __fastcall Model_CompileNodeTree(ModelNode* node, ModelObjectName* names);
void __fastcall Model_LoadPackage(const char* name, const f32* tint, u32 flags, u32 set1, u32 clear1, u32 set2,
                                  u32 clear2);
ModelDef* __fastcall Model_Find(const char* name);
ModelInst* __fastcall Model_CreateInst(const char* name, ModelDef* def);
ModelInst* __fastcall Model_InitSimpleInst(ModelDef* def, ModelInst* inst);
ModelInst* __fastcall Model_CloneSingleInst(const char* name);
void __fastcall Model_SetCloneColour(ModelInst* inst, const u8* rgba);
void __fastcall Model_FreeInst(ModelInst* inst);
void __fastcall Model_UncacheDef(ModelDef* def);
void __fastcall Model_Uncache(ModelInst* inst);
ModelDef* __fastcall Model_FindSimple(const char* name);
void __fastcall Model_SetLod(ModelInst* inst, s32 lod);
u8 __fastcall Model_ShowShadow(ModelInst* inst);
u32 __fastcall Model_GetVisibleViews(ModelView* views, ModelInst* inst, const HalVec3* pos, f32 radius, f32* dist2Out);
u32 __fastcall Model_SphereVisibleViews(ModelView* views, const HalVec3* pos, f32 radius);
u8 __fastcall Model_Draw(ModelView* views, ModelInst* inst, const HalVec3* pos, f32 radius, s32 list);
void __thiscall Model_Fade(ModelInst* inst, f32 dist2);
u8 __fastcall Model_DrawFrame(ModelView* views, ModelInst* inst, const ObjFrame* frame, f32 scale, f32 distScale,
                              s32 list);
void __fastcall Model_Link(ModelView* views, ModelInst* inst, u32 viewMask, s32 list);
void __fastcall Model_FreeSphere(ModelInst* inst);
ModelInstNode* __fastcall Model_GetNode(ModelInst* inst, const char* name, ModelNode* P32* defNode);
ModelObjectName* __fastcall Model_GetObject(ModelInst* inst, const char* name, HalObject* P32* object);
HalObject* __fastcall Model_FindInstObject(HalNode* node, const HalObject* source);
void __fastcall Model_GetNodeMatrix(HalMatrix* out, const ModelInstNode* node);
void __fastcall Model_GetNodePivot(HalVec3* out, const ModelInstNode* node, const ModelNode* defNode);
f32 __fastcall Model_GetRadius(const ModelInst* inst);
void __fastcall Model_SetFlags(ModelInst* inst, HalObject* objects, u32 set1, u32 clear1, u32 set2, u32 clear2);
void __fastcall Model_ReplaceMaterial(HalObject* object, u16 from, u16 to);
u32 __fastcall Model_CountLocators(ModelInst* inst, const char* name, s32* group);
s32 __fastcall Model_GetLocatorFrame(ModelInst* inst, const char* name, s32 n, ObjFrame* out, HalMatrix* mtx,
                                     s32 mtxValid);
s32 __fastcall Model_GetLocatorFrameEx(ModelInst* inst, const char* name, s32 n, s32* group, ObjFrame* out,
                                       HalMatrix* mtx, s32 mtxValid);
ObjFrame* __fastcall Model_GetLocator(ModelInst* inst, const char* name, s32 n);
u8 __fastcall Model_FirstLocator(ModelInst* inst, ModelLocatorIter* it);
u8 __fastcall Model_NextLocator(ModelLocatorIter* it);
void __fastcall Model_SetObjectFlags(HalObject* object, u32 set1, u32 clear1, u32 set2, u32 clear2);
void __fastcall Model_SetNodeFlags(HalNode* node, u32 set1, u32 clear1, u32 set2, u32 clear2);
void __fastcall Model_RelocObjects(HalObject* object, u32 base, u32 geomBase, const u16* materials,
                                   ModelObjectName* names, u8 lit);
void __fastcall Model_RelocNodes(ModelNode* node, u32 base, u32 geomBase, const u16* materials, ModelObjectName* names,
                                 u8 lit);
void __fastcall Model_TintObjects(HalObject* object, const f32* tint);
void __fastcall Model_TintNodes(HalNode* node, const f32* tint);
void __fastcall Model_MarkGlows(ModelDef* def);

// model_stream.c
void __cdecl Stream_Init(void);
void __cdecl Stream_DeleteThread(void);
void __cdecl Stream_StartThread(void);
void __stdcall Stream_Update(f32 dt);
void __cdecl Stream_Flush(void);
void __fastcall Stream_AddModel(ModelDef* def, const char* resName, u32 base, u32 geomBase, const u16* materials);
void __fastcall Stream_Request(ModelDef* def);

// collide.c
const HalMatrix* __fastcall Model_GetNodeMatrixTemp(const ModelInstNode* node, HalMatrix* scratch);

// model_ray.c
f32* __fastcall Model_GetBoundingSphere(ModelInst* inst);
u8 __fastcall Ray_HitsSphere(const f32* sphere, const HalVec3* origin, const HalVec3* delta);
s32 __fastcall Model_RayTest(ModelInst* inst, const HalVec3* origin, const HalVec3* delta, ModelHit* out, f32 maxT);
s32 __fastcall Model_RayTestShapes(ModelInst* inst, const HalVec3* origin, const HalVec3* delta, ModelHit* out,
                                   f32 maxT);
