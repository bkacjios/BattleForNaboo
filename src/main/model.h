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
    MODEL_BUCKETS  = 25,
    // A package is used where it was loaded, its offsets turned into pointers. Where a pointer is larger than an offset, the
    // structures with pointers are made anew from the ...File records at the end of this header (model.c, Package_Build).
    MODELS_IN_PLACE = sizeof(void*) == 4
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
    ModelNode* node;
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
    HalObject* objects[1];
} ModelLod;

typedef struct ModelNodeName {
    char name[9];           // the list ends at name[0] == 0
    u8   node;
} ModelNodeName;
RE_LAYOUT(ModelNodeName, 0xa);

typedef struct ModelObjectName {
    HalObject* object;      // the list ends at NULL
    char name[8];
} ModelObjectName;

// A named group of frames on a node; the frames follow. The list ends at name[0] == 0.
typedef struct ModelLocator {
    char name[6];
    u8   node;
    u8   count;
} ModelLocator;
RE_LAYOUT(ModelLocator, 8);

// Steps through the locator groups of a model.
typedef struct ModelLocatorIter {
    char name[6];
    u16  count;
    ModelLocator* next;
} ModelLocatorIter;

enum { MODELSHAPE_BOX = 0, MODELSHAPE_CYLINDER = 1 };

typedef struct ModelShape {
    u8 type;                // +00
    u8 node;                // +01 0xff ends the list
    u8 pad_02[2];
    HalVec3 min;            // +04 cylinder: centre of the bottom
    HalVec3 max;            // +10 cylinder: x = height, y = radius squared
} ModelShape;
RE_LAYOUT(ModelShape, 0x1c);

typedef struct ModelDef {
    char   name[16];            // +00 not terminated when 16 long
    ModelNode* root;            // +10
    ModelSkeleton* skeleton;    // +14
    ModelLod* lods[5];          // +18
    ModelNodeName* nodeNames;   // +2c
    ModelObjectName* objectNames; // +30 objects that are not cached or streamed
    ModelLocator* locators;     // +34
    f32    radius;              // +38
    f32    unk_3c;              // size of the model in the world, multiplied by the actor's scale
    void* unk_40;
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
    ModelShape* shapes;         // +64
    union {
        u8 unk_68[0x18];
        struct {
            HalVec3 boxLow;     // +68 corners of the box round the model
            HalVec3 boxHigh;    // +74
        };
    };
} ModelDef;                     // 0x80
RE_CHECK_LAYOUT32(sizeof(ModelDef) == 0x80, "ModelDef");
RE_CHECK_LAYOUT32(__builtin_offsetof(ModelDef, shapes) == 0x64, "ModelDef");

// ---- the records of a NAME_HOB resource as the file has them: an offset from the file's start in the place of each pointer,
// 0 for none. Names, locators, shapes, vertices, normals, polygons and animations hold no pointers.

typedef struct HalNodeFile {
    u32 next, prev, children;
    u32 data;               // +0c always the ModelNodeFile's own draw part
} HalNodeFile;

typedef struct ModelNodeFile {  // ModelNode
    HalNodeFile node;
    u32         objects;    // +10
    HalMatrix   local;      // +14 made by the loader
    u32         flags;      // +44
    HalVec3     pivot;
    HalVec3     scale;
    HalQuat     rot;
    HalVec3     offset;
} ModelNodeFile;
RE_LAYOUT(ModelNodeFile, 0x7c);

// A word stands before each: the offset of the end of its geometry.
typedef struct HalObjectFile {  // HalObject
    u32 next, source;
    u32 flags;              // +08
    u32 renderFlags;        // +0c
    u32 lights;
    u32 unk_14;             // +14 always 0xffffffff
    u32 unk_18, unk_1c;
    u32 prims;              // +20 one HalMeshFile
    u32 verts, normals;
    u32 flags2;             // +2c
    u32 frameStamp;
    u32 solidDL, transDL, dlBlocks, unk_40, dlTail;
    u16 numVerts, numNormals;   // +48
    f32 fogDist;            // +4c
} HalObjectFile;
RE_LAYOUT(HalObjectFile, 0x50);

typedef struct HalMeshFile {    // HalMesh; the polygons follow
    u32 next, prev;         // always 0
    u32 polys;
    u32 numPolys;
} HalMeshFile;
RE_LAYOUT(HalMeshFile, 0x10);

typedef struct ModelSkeletonFile {
    u16 numNodes;
    u16 numObjects;
    struct {
        u32 links;
        u32 node;
    } nodes[1];
} ModelSkeletonFile;
RE_LAYOUT(ModelSkeletonFile, 0xc);

typedef struct ModelLodFile {
    u16 numNodes;
    u16 numObjects;
    u32 objects[1];
} ModelLodFile;
RE_LAYOUT(ModelLodFile, 8);

typedef struct ModelObjectNameFile {
    u32 object;
    char name[8];
} ModelObjectNameFile;
RE_LAYOUT(ModelObjectNameFile, 0xc);

typedef struct ModelDefFile {   // ModelDef
    char name[16];
    u32  root;              // +10
    u32  skeleton;          // +14
    u32  lods[5];           // +18
    u32  nodeNames;         // +2c
    u32  objectNames;       // +30
    u32  locators;          // +34
    f32  radius;            // +38
    f32  unk_3c;
    u32  unk_40;            // an AnimDataFile (world/anim.h)
    u16  flags;             // +44 0, as the next four
    u16  unk_46;
    u16  unk_48;
    u16  refCount;
    u16  drawCount;
    u8   numLods;
    u8   scrollSet;
    f32  drawScale;         // +50
    f32  sphereRadius2;
    HalVec3 sphereCentre;
    u32  shapes;            // +64
    HalVec3 boxLow;
    HalVec3 boxHigh;
} ModelDefFile;
RE_LAYOUT(ModelDefFile, 0x80);

typedef struct ModelPackageFile {
    u16 numModels;
    u16 unk_02;
    u32 headerSize;         // without the first word; the geometry follows
    ModelDefFile models[1];
} ModelPackageFile;
RE_LAYOUT(ModelPackageFile, 0x88);

typedef struct ModelInstNode {
    HalNode     node;       // +00 prev is the parent
    HalNodeData draw;       // +10
} ModelInstNode;            // 0x44
RE_CHECK_LAYOUT32(sizeof(ModelInstNode) == 0x44, "ModelInstNode");

typedef struct ModelInst {
    ModelDef* def;          // +00
    f32* lodDist;         // +04 five squared distances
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
RE_CHECK_LAYOUT32(sizeof(ModelSimpleInst) == 0xa4, "ModelSimpleInst");

typedef struct ModelDirEntry {
    u16   next;             // in the bucket or the free list, 0xffff = end
    u16   pad_02;
    ModelDef* def;
    void* block;            // the package, on its first model
} ModelDirEntry;

// What a view shows: planes point inwards.
typedef struct ModelCamera {
    HalVec3 pos;            // +00
    u8  unk_0c[0x24];
    f32 planes[5][4];       // +30 the last is the viewing direction
    HalVec3 eye;            // +80 the point of the view volume
    HalVec3 corners[4];     // +8c its far corners
} ModelCamera;

// A view to draw into: the lists of the view, and the two nodes it adds itself, before and after the models.
typedef struct ModelView {
    HalView* view;
    ModelCamera* camera;    // NULL ends the views
    HalNode* lists[6];      // +08
    HalNode farNode;        // +20
    HalNode nearNode;       // +30
    HalNodeData farData;    // +40
    HalNodeData nearData;   // +74
    HalObject farObject;    // +a8 its prims: the view's sprites (FxView.sprites)
    HalObject nearObject;   // +f8
} ModelView;                // 0x148
RE_LAYOUT32(ModelView, 0x148);
RE_CHECK_LAYOUT32(offsetof(ModelView, farObject.prims) == 0xc8, "ModelView.farObject.prims");

// Data of message 4 (draw).
typedef struct ModelViewsMsg {
    ModelView views[2];
    f32 seconds;            // +290
} ModelViewsMsg;
RE_LAYOUT32(ModelViewsMsg, 0x294);

typedef struct ModelHit {
    u32     unk_00;
    HalVec3 pos;            // +04
    HalVec3 normal;         // +10
    f32     t;              // +1c along the ray, 1 = its end
    f32     dist;           // +20
    f32     volume;         // +24 of the shape hit
    ModelNodeName* part;    // +28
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
u32 Model_ObjectSize(const HalObject* object);
void Model_CopyObject(HalObject* copy, const HalObject* object);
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
ModelInstNode* __fastcall Model_GetNode(ModelInst* inst, const char* name, ModelNode** defNode);
ModelObjectName* __fastcall Model_GetObject(ModelInst* inst, const char* name, HalObject** object);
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
void __fastcall Model_RelocObjects(HalObject* object, uintptr_t base, uintptr_t geomBase, const u16* materials,
                                   ModelObjectName* names, u8 lit);
void __fastcall Model_RelocNodes(ModelNode* node, uintptr_t base, uintptr_t geomBase, const u16* materials,
                                 ModelObjectName* names, u8 lit);
void __fastcall Model_TintObjects(HalObject* object, const f32* tint);
void __fastcall Model_TintNodes(HalNode* node, const f32* tint);
void __fastcall Model_MarkGlows(ModelDef* def);

// model_stream.c
void __cdecl Stream_Init(void);
void __cdecl Stream_DeleteThread(void);
void __cdecl Stream_StartThread(void);
void __stdcall Stream_Update(f32 dt);
void __cdecl Stream_Flush(void);
void __fastcall Stream_AddModel(ModelDef* def, const char* resName, uintptr_t base, uintptr_t geomBase,
                                const u16* materials);
void __fastcall Stream_Request(ModelDef* def);

// collide.c
const HalMatrix* __fastcall Model_GetNodeMatrixTemp(const ModelInstNode* node, HalMatrix* scratch);

// model_ray.c
f32* __fastcall Model_GetBoundingSphere(ModelInst* inst);
u8 __fastcall Ray_HitsSphere(const f32* sphere, const HalVec3* origin, const HalVec3* delta);
s32 __fastcall Model_RayTest(ModelInst* inst, const HalVec3* origin, const HalVec3* delta, ModelHit* out, f32 maxT);
s32 __fastcall Model_RayTestShapes(ModelInst* inst, const HalVec3* origin, const HalVec3* delta, ModelHit* out,
                                   f32 maxT);
