// Models: loading packages, the directory, instances, drawing and named parts. See model.h.
#include "re/hook.h"
#include "gsys/gsys.h"
#include "dx_glue/d3d.h"
#include "main/fx_scroll.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/room.h"
#include "main/texpool.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
#define g_HighColorTextures RE_GLOBAL(0x0054303D, u8)
#define g_LowMemory     RE_GLOBAL(0x00543418, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)

#define g_ModelBuckets       RE_ARRAY(0x00543C90, u16)              // [25]
#define g_ModelCountA        RE_GLOBAL(0x00543CC2, u16)             // instances with INSTF_COUNT_A
RE_VAR(0x00543CC4, u8*, g_ModelSimplePool);
RE_VAR_DEF(0x00543CC4, 4, u8*, g_ModelSimplePool);
#define g_ModelDirFree       RE_GLOBAL(0x00543CC8, u16)
#define g_ModelCountB        RE_GLOBAL(0x00543CCA, u16)
RE_VAR(0x00543CCC, ModelDirEntry*, g_ModelDir);
RE_VAR_DEF(0x00543CCC, 4, ModelDirEntry*, g_ModelDir);
#define g_ModelSimpleNumFree RE_GLOBAL(0x00543CD0, u8)
#define g_ModelSimpleFree    RE_ARRAY(0x00543CD4, u8)               // [96]
#define g_ModelChromeMaterial RE_GLOBAL(0x00543D34, u16)            // 0xffff = none
#define g_ModelSimpleUsed    RE_GLOBAL(0x00543D38, s32)
#define g_ModelEnvMaterial   RE_GLOBAL(0x00543D3C, u16)
#define g_ModelDirSize       RE_GLOBAL(0x00543D3E, u16)
#define g_ModelSphereNumFree RE_GLOBAL(0x00544666, u16)
#define g_ModelSphereFree    RE_ARRAY(0x0054468C, u8)               // [128]
#define g_ModelLodDist       RE_ARRAY(0x00523490, f32)              // [5] default

RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x0040CF00, void, __fastcall, hal_UncacheObject, (HalObject* object));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x00459750, void, __fastcall, Model_SetAlpha, (ModelInst* inst, u8 alpha));
RE_FUNC(0x004A36A0, void, __fastcall, Anim_Bind, (ModelDef* def));
RE_FUNC(0x004DF120, void, __fastcall, FxScroll_AddDef, (ModelDef* def, u32 set));   // empty in the released game
RE_FUNC(0x004DF140, void, __fastcall, FxScroll_AddInst, (ModelDef* def, ModelInst* inst, u16 set));

enum { SIMPLE_INST_SIZE = sizeof(ModelSimpleInst), NUM_SIMPLE = 0x60, NUM_SPHERES = 0x80 };

static HalObject* SimpleObject(ModelInst* inst)
{
    return &((ModelSimpleInst*)inst)->object;
}

// ---------------------------------------------------------------- directory

void __fastcall Model_InitSystem(u16 chromeMaterial, u16 envMaterial)
{
    g_ModelDirSize = g_LowMemory ? 0x60 : 0x80;
    g_ModelDir = gsys_malloc(g_ModelDirSize * sizeof(ModelDirEntry), 0);
    for (s32 i = 0; i < g_ModelDirSize; i++)
        g_ModelDir[i].next = (u16)(i + 1);
    g_ModelDir[g_ModelDirSize - 1].next = 0xffff;
    for (s32 i = 0; i < MODEL_BUCKETS; i++)
        g_ModelBuckets[i] = 0xffff;
    for (s32 i = 0; i < NUM_SPHERES; i++)
        g_ModelSphereFree[i] = (u8)(i + 1);
    g_ModelSphereNumFree = NUM_SPHERES - 1;
    g_ModelDirFree = 0;
    g_ModelCountB = 0;
    g_ModelCountA = 0;
    g_ModelSimplePool = gsys_malloc(NUM_SIMPLE * SIMPLE_INST_SIZE, 0);
    for (s32 i = 0; i < NUM_SIMPLE; i++)
        g_ModelSimpleFree[i] = (u8)i;
    g_ModelSimpleNumFree = NUM_SIMPLE;
    g_ModelSimpleUsed = 0;
    Stream_Init();
    g_ModelEnvMaterial = envMaterial;
    g_ModelChromeMaterial = chromeMaterial;
    FxScroll_Reset();
}
RE_HOOK(0x00430E90, Model_InitSystem);

// Quirk: the directory and the pool of simple instances are not freed, nor are the entries put on the free list.
void __cdecl Model_FreeAll(void)
{
    Stream_DeleteThread();
    for (s32 i = 0; i < MODEL_BUCKETS; i++) {
        while (g_ModelBuckets[i] != 0xffff) {
            ModelDirEntry* e = &g_ModelDir[g_ModelBuckets[i]];
            if (e->block != NULL) {
                gsys_free(e->block);
                e = &g_ModelDir[g_ModelBuckets[i]];
            }
            g_ModelBuckets[i] = e->next;
        }
    }
    FxScroll_Shutdown();
}
RE_HOOK(0x00430FF0, Model_FreeAll);

static s32 IsNamedObject(const ModelObjectName* names, const HalObject* object)
{
    for (; names->object != NULL; names++) {
        if (names->object == object)
            return 1;
    }
    return 0;
}

// Builds the display lists of all objects that are not in names.
void __fastcall Model_CompileNodeTree(ModelNode* node, ModelObjectName* names)
{
    for (; node != NULL; node = (ModelNode*)node->node.next) {
        for (HalObject* o = node->node.data->objects; o != NULL; o = o->next) {
            if (!IsNamedObject(names, o)) {
                Nop_439BA0();
                hal_CompileObject(o);
                Nop_439BC0();
            }
        }
        if (node->node.children != NULL)
            Model_CompileNodeTree((ModelNode*)node->node.children, names);
    }
}
RE_HOOK(0x00431070, Model_CompileNodeTree);

static void* LoadResource(const char* name, u32 length, void* data)
{
    s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, length, data);
    gsys_UnloadResource(g_GameThreadId, slot);
    return data;
}

// The NAME_HMT resource.
typedef struct ModelMaterials {
    u16 numMaterials;
    u16 unk_02;
    u16 numTextures;
    u16 unk_06;
    u32 textures;               // offsets of the HalTexInfoFile records, then a 0
    HalMaterial materials[1];
} ModelMaterials;
RE_LAYOUT(ModelMaterials, 0x30);

typedef struct ModelPackage {
    u16 numModels;
    u16 unk_02;
    u32 headerSize;             // without the first word; the geometry follows
    ModelDef models[1];
} ModelPackage;
RE_LAYOUT32(ModelPackage, 0x88);

// The table of the textures, which ends at NULL. A record's offsets count from the record itself. In place, or where pointers
// are larger a block of its own: the table and the descriptions.
static HalTexInfo** MakeTextures(ModelMaterials* mt)
{
    u32* offsets = (u32*)((u8*)mt + mt->textures);
#if UINTPTR_MAX > 0xffffffffu
    u32 num = 0;
    while (offsets[num] != 0)
        num++;
    HalTexInfo** textures = gsys_malloc((num + 1) * sizeof(HalTexInfo*) + num * sizeof(HalTexInfo), 0);
    HalTexInfo* tex = (HalTexInfo*)(textures + num + 1);
    for (u32 i = 0; i < num; i++) {
        HalTexInfoFile* file = (HalTexInfoFile*)((u8*)mt + offsets[i]);
        textures[i] = HalTexInfo_FromFile(&tex[i], file, file);
    }
    textures[num] = NULL;
    return textures;
#else
    mt->textures = (u32)offsets;
    for (; *offsets != 0; offsets++) {
        HalTexInfo* tex = (HalTexInfo*)((u8*)mt + *offsets);
        *offsets = (u32)tex;
        if (tex->palette != NULL)
            tex->palette += (u32)tex;
        if (tex->name != NULL)
            tex->name += (u32)tex;
        for (s32 i = 0; i < 8; i++) {
            if (tex->mip[i] != NULL)
                tex->mip[i] += (u32)tex;
        }
    }
    return (HalTexInfo**)mt->textures;
#endif
}

// Fewer colours and smaller sizes, as the settings and the card ask for.
static void AdaptTextures(HalTexInfo** textures, u32 flags)
{
    for (HalTexInfo** p = textures; *p != NULL; p++) {
        HalTexInfo* tex = *p;
        if (!g_HighColorTextures && !(flags & 2))
            Texture_ReduceColours(tex);
        if (g_d3dMaxTextureWidth != 0 && g_d3dMaxTextureHeight != 0) {
            while ((u32)(s16)tex->width > g_d3dMaxTextureWidth || (u32)(s16)tex->height > g_d3dMaxTextureHeight) {
                if (!Texture_HalveSize(tex)) {
                    tex->width = (u16)((s16)tex->width >> 1);
                    tex->height = (u16)((s16)tex->height >> 1);
                }
            }
        }
    }
}

#if UINTPTR_MAX > 0xffffffffu
// ---- the structures of a NAME_HOB resource with pointers larger than the file's offsets

typedef struct PackageBuilder {
    u8*    file;
    u32    size;
    u8*    out;                 // the structures go here
    size_t used;
    void** made;                // for each word of the file: the structure made of the record that starts there
} PackageBuilder;

static void* Build_New(PackageBuilder* b, size_t size)
{
    void* p = b->out + b->used;
    b->used += (size + 7) & ~(size_t)7;
    return p;
}

// What the file has at an offset; data without pointers is used there. NULL for 0 and for what is not in the file.
static void* Build_Data(const PackageBuilder* b, u32 offset)
{
    return offset == 0 || offset >= b->size ? NULL : b->file + offset;
}

// The structure that was made of the record at an offset, NULL if there is none.
static void* Build_Made(const PackageBuilder* b, u32 offset)
{
    return offset == 0 || offset >= b->size ? NULL : b->made[offset / 4];
}

static HalMesh* Build_Mesh(PackageBuilder* b, u32 offset)
{
    HalMesh* first = NULL;
    HalMesh** link = &first;
    const HalMeshFile* f;
    for (; (f = Build_Data(b, offset)) != NULL; offset = f->next) {
        if ((*link = Build_Made(b, offset)) != NULL)
            break;
        HalMesh* m = Build_New(b, sizeof(HalMesh));
        b->made[offset / 4] = *link = m;
        memset(m, 0, sizeof(HalMesh));      // unk_04, the mesh before: no file has it
        m->polys = Build_Data(b, f->polys);
        m->numPolys = f->numPolys;
        link = &m->next;
    }
    return first;
}

// An object and, in the list of a node, those after it.
static HalObject* Build_Object(PackageBuilder* b, u32 offset, bool list)
{
    HalObject* first = NULL;
    HalObject** link = &first;
    const HalObjectFile* f;
    for (; (f = Build_Data(b, offset)) != NULL; offset = list ? f->next : 0) {
        if ((*link = Build_Made(b, offset)) != NULL)
            break;
        HalObject* o = Build_New(b, sizeof(HalObject));
        b->made[offset / 4] = *link = o;
        memset(o, 0, sizeof(HalObject));
        o->flags = f->flags;
        o->renderFlags = f->renderFlags;
        o->colour = f->unk_14;
        o->prims = Build_Mesh(b, f->prims);
        o->verts = Build_Data(b, f->verts);
        o->normals = Build_Data(b, f->normals);
        o->flags2 = f->flags2;
        o->frameStamp = f->frameStamp;
        o->numVerts = f->numVerts;
        o->numNormals = f->numNormals;
        o->fogDist = f->fogDist;
        link = &o->next;
    }
    return first;
}

// A node with its objects, its children and the nodes after it.
static ModelNode* Build_Node(PackageBuilder* b, u32 offset)
{
    HalNode* first = NULL;
    HalNode** link = &first;
    const ModelNodeFile* f;
    for (; (f = Build_Data(b, offset)) != NULL; offset = f->node.next) {
        if ((*link = Build_Made(b, offset)) != NULL)
            break;
        ModelNode* n = Build_New(b, sizeof(ModelNode));
        b->made[offset / 4] = n;
        *link = &n->node;
        n->node.next = NULL;
        n->node.prev = Build_Made(b, f->node.prev);     // the parent
        n->node.data = f->node.data != 0 ? &n->draw : NULL;
        n->draw.local = f->local;
        n->flags = f->flags;
        n->pivot = f->pivot;
        n->scale = f->scale;
        n->rot = f->rot;
        n->offset = f->offset;
        n->draw.objects = Build_Object(b, f->objects, true);
        n->node.children = (HalNode*)Build_Node(b, f->node.children);
        link = &n->node.next;
    }
    return (ModelNode*)first;
}

static ModelSkeleton* Build_Skeleton(PackageBuilder* b, u32 offset)
{
    const ModelSkeletonFile* f = Build_Data(b, offset);
    if (f == NULL)
        return NULL;
    ModelSkeleton* sk = Build_New(b, sizeof(ModelSkeleton) + f->numNodes * sizeof(ModelSkelNode));
    sk->numNodes = f->numNodes;
    sk->numObjects = f->numObjects;
    for (u32 i = 0; i < f->numNodes; i++) {
        sk->nodes[i].links = f->nodes[i].links;
        sk->nodes[i].node = Build_Made(b, f->nodes[i].node);
    }
    return sk;
}

// The objects of the first level are those of the nodes; the other levels have their own. The last is the shadow: one group, whatever
// numNodes says.
static ModelLod* Build_Lod(PackageBuilder* b, u32 offset, s32 level)
{
    const ModelLodFile* f = Build_Data(b, offset);
    if (f == NULL)
        return NULL;
    u32 groups = level == MODEL_NUM_LODS && f->numNodes > 1 ? 1 : f->numNodes;
    u32 num = 0;
    for (u32 i = 0; i < groups; i++) {
        while (f->objects[num] != 0)
            num++;
        num++;
    }
    ModelLod* lod = Build_New(b, sizeof(ModelLod) + num * sizeof(HalObject*));
    lod->numNodes = f->numNodes;
    lod->numObjects = f->numObjects;
    for (u32 i = 0; i < num; i++)
        lod->objects[i] = level == 0 ? Build_Made(b, f->objects[i]) : Build_Object(b, f->objects[i], false);
    return lod;
}

static ModelObjectName* Build_ObjectNames(PackageBuilder* b, u32 offset)
{
    const ModelObjectNameFile* f = Build_Data(b, offset);
    u32 num = 0;
    while (f != NULL && f[num].object != 0)
        num++;
    ModelObjectName* names = Build_New(b, (num + 1) * sizeof(ModelObjectName));
    for (u32 i = 0; i < num; i++) {
        names[i].object = Build_Made(b, f[i].object);
        memcpy(names[i].name, f[i].name, sizeof names[i].name);
    }
    memset(&names[num], 0, sizeof(ModelObjectName));
    return names;
}

static void Build_Models(PackageBuilder* b)
{
    const ModelPackageFile* in = (const ModelPackageFile*)b->file;
    ModelPackage* out = Build_New(b, sizeof(ModelPackage) + in->numModels * sizeof(ModelDef));
    out->numModels = in->numModels;
    out->unk_02 = in->unk_02;
    out->headerSize = in->headerSize;
    for (u32 i = 0; i < in->numModels; i++) {
        const ModelDefFile* f = &in->models[i];
        ModelDef* def = &out->models[i];
        memset(def, 0, sizeof(ModelDef));
        memcpy(def->name, f->name, sizeof def->name);
        def->radius = f->radius;
        def->scale = f->scale;
        def->flags = f->flags;
        def->glowSet = f->glowSet;
        def->unk_48 = f->unk_48;
        def->refCount = f->refCount;
        def->drawCount = f->drawCount;
        def->numLods = f->numLods;
        def->scrollSet = f->scrollSet;
        def->drawScale = f->drawScale;
        def->sphereRadius2 = f->sphereRadius2;
        def->sphereCentre = f->sphereCentre;
        def->boxLow = f->boxLow;
        def->boxHigh = f->boxHigh;
        // The nodes and the objects first: the tables only name them.
        def->root = Build_Node(b, f->root);
        for (s32 l = 0; l < 5; l++)
            def->lods[l] = Build_Lod(b, f->lods[l], l);
        def->skeleton = Build_Skeleton(b, f->skeleton);
        def->objectNames = Build_ObjectNames(b, f->objectNames);
        def->nodeNames = Build_Data(b, f->nodeNames);
        def->locators = Build_Data(b, f->locators);
        def->shapes = Build_Data(b, f->shapes);
        def->anim = Build_Data(b, f->anim);
    }
}

// Makes the package of a file: one block as the original has, with the structures and behind them the whole file, whose geometry,
// names, locators, shapes and animations are used where they are. Frees `file`.
static ModelPackage* Package_Build(void* file, u32 size)
{
    PackageBuilder b = {file, size, NULL, 0, NULL};
    const u32 madeSize = (size / 4 + 1) * sizeof(void*);
    b.made = gsys_malloc(madeSize, 0);
    // A first run into spare memory counts. Nothing takes more than twice its size in the file, but for the extra elements of the
    // tables: up to 0x100 bytes for a model.
    b.out = gsys_malloc(size * 2 + ((const ModelPackageFile*)file)->numModels * 0x100 + 0x100, 0);
    memset(b.made, 0, madeSize);
    Build_Models(&b);
    const size_t used = b.used;
    gsys_free(b.out);

    b.out = gsys_malloc((u32)used + size, 0x100);
    b.file = b.out + used;
    b.used = 0;
    memcpy(b.file, file, size);
    memset(b.made, 0, madeSize);
    Build_Models(&b);
    gsys_free(b.made);
    gsys_free(file);
    return (ModelPackage*)b.out;
}
#endif

// base is 0 for the structures of Package_Build, which have pointers already.
#define RELOC(field, base) ((field) = (void*)((uintptr_t)(field) + (uintptr_t)(base)))

// Loads the package `name` and enters its models in the directory. tint (red, green, blue) scales the vertex colours if
// it is not NULL. flags: 2 keeps the texture colours, bits 8-11 are the scroll set. The other arguments change the flags
// of all objects (Model_SetObjectFlags).
// Quirk: flags 1 (compile now) and 4 (stream the geometry) are masked off first, so their code below never runs.
// Quirk: a package without materials is not entered, and the material resource stays allocated.
void __fastcall Model_LoadPackage(const char* name, const f32* tint, u32 flags, u32 set1, u32 clear1, u32 set2,
                                  u32 clear2)
{
    char resName[0x50];

    flags &= 0xfffa;
    u8 compile = flags & 1;

    sprintf(resName, "%s_HMT", name);
    u32 length = gsys_GetResourceLength(g_LevelResGroup, resName);
    ModelMaterials* mt = gsys_malloc(length, length < 0x23f00 ? 4 : 0);
    LoadResource(resName, length, mt);
    if (mt->numTextures == 0)
        mt->textures = 0;
    HalTexInfo** textures = NULL;
    if (mt->textures != 0) {
        textures = MakeTextures(mt);
        AdaptTextures(textures, flags);
    }

    if (mt->numMaterials == 0)
        return;
    u32 idBytes = mt->numMaterials * 2 + 2;
    u16* ids = gsys_malloc(idBytes, 4);
    if (ids == NULL)
        ids = gsys_malloc(mt->numMaterials * 2 + 2, 0);
    if (textures != NULL) {
        s32 i;
        for (i = 0; i < mt->numMaterials; i++) {
            HalMaterial* m = &mt->materials[i];
            ids[i] = hal_MaterialCreateAuto(m, (*(u8*)&m->flags & 1) ? textures[m->texture] : NULL, 0);
        }
        ids[i] = 0xffff;
    }
#if UINTPTR_MAX > 0xffffffffu
    if (textures != NULL)
        gsys_free(textures);
#endif
    gsys_free(mt);

    sprintf(resName, "%s_HOB", name);
    length = gsys_GetResourceLength(g_LevelResGroup, resName);
    u32 memFlags = compile || (flags & 4) ? 4 : 0x100;
    ModelPackage* geom = gsys_malloc(length, memFlags);
    if (geom == NULL)
        geom = gsys_malloc(length, 0x100);
    LoadResource(resName, length, geom);
#if UINTPTR_MAX > 0xffffffffu
    geom = Package_Build(geom, length);
#endif

    // When the geometry is not kept, the models get a block of their own.
    ModelPackage* pkg = geom;
    if (compile || (flags & 4)) {
        pkg = gsys_malloc(geom->headerSize + 4, 0x100);
        hal_MemCopy(pkg, geom, geom->headerSize + 4);
    }
    const uintptr_t base = MODELS_IN_PLACE ? (uintptr_t)pkg : 0;
    const uintptr_t geomBase = MODELS_IN_PLACE ? (uintptr_t)geom : 0;

    u8 changeFlags = set1 != 0 || clear1 != 0 || set2 != 0 || clear2 != 0;
    u8 lit = (set2 >> 2) & 1;
    for (s32 n = 0; n < pkg->numModels; n++) {
        ModelDef* def = &pkg->models[n];
        def->flags = MODELF_SIMPLE;
        def->refCount = 1;
        def->glowSet = 0;
        def->scrollSet = (flags >> 8) & 0xf;
        RELOC(def->nodeNames, base);
        RELOC(def->objectNames, base);
        ModelObjectName* names = def->objectNames;
        for (ModelObjectName* o = names; o->object != NULL; o++)
            RELOC(o->object, base);
        RELOC(def->locators, base);
        RELOC(def->shapes, base);
        if (def->root != NULL)
            RELOC(def->root, base);
        if (def->skeleton != NULL) {
            RELOC(def->skeleton, base);
            ModelSkeleton* sk = def->skeleton;
            for (s32 i = 0; i < sk->numNodes; i++)
                RELOC(sk->nodes[i].node, base);
            if (sk->numNodes > 1 || sk->numObjects > 1)
                def->flags &= ~MODELF_SIMPLE;
            if (def->anim != NULL) {
                RELOC(def->anim, base);
                Anim_Bind(def);
            }
        }
        def->flags &= ~MODELF_NORMALS;

        // The first level's objects belong to the node tree, which is relocated below.
        for (s32 l = 0; l < 5; l++) {
            if (def->lods[l] == NULL)
                continue;
            RELOC(def->lods[l], base);
            ModelLod* lod = def->lods[l];
            HalObject** p = lod->objects;
            for (s32 group = 0; group < lod->numNodes; group++, p++) {
                for (; *p != NULL; p++) {
                    RELOC(*p, base);
                    if (l > 0) {
                        (*p)->next = NULL;
                        Model_RelocObjects(*p, base, geomBase, ids, names, lit);
                        if (tint != NULL)
                            Model_TintObjects(*p, tint);
                        if (changeFlags)
                            Model_SetObjectFlags(*p, set1, clear1, set2, clear2);
                    }
                    if ((*p)->normals != NULL)
                        def->flags |= MODELF_NORMALS;
                }
                if (l == 4)
                    break;
            }
        }

        s32 numLods = 1;
        while (numLods < MODEL_NUM_LODS && def->lods[numLods] != NULL)
            numLods++;
        def->numLods = (u8)(numLods - 1);

        Model_RelocNodes(def->root, base, geomBase, ids, names, lit);
        if (changeFlags)
            Model_SetNodeFlags(&def->root->node, set1, clear1, set2, clear2);
        if (tint != NULL)
            Model_TintNodes(&def->root->node, tint);
        if (flags & 0xf00)
            FxScroll_AddDef(def, (flags >> 8) & 0xf);
        Model_MarkGlows(def);

        if (compile) {
            Model_CompileNodeTree(def->root, names);
            for (s32 l = 1; l < 5; l++) {
                ModelLod* lod = def->lods[l];
                if (lod == NULL)
                    continue;
                HalObject** p = lod->objects;
                for (s32 group = 0; group < lod->numNodes; group++, p++) {
                    for (; *p != NULL; p++) {
                        Nop_439BA0();
                        hal_CompileObject(*p);
                        Nop_439BC0();
                    }
                    if (l == 4)
                        break;
                }
            }
            def->refCount = 1;
            def->flags |= MODELF_KEEP;
        }

        s32 sum = 0;
        for (s32 i = 0; i < 16 && def->name[i] != 0; i++)
            sum += (s8)def->name[i];
        u16* bucket = &g_ModelBuckets[sum % MODEL_BUCKETS];
        u16 index = g_ModelDirFree;
        ModelDirEntry* e = &g_ModelDir[index];
        g_ModelDirFree = e->next;
        e->next = *bucket;
        *bucket = index;
        e->def = def;
        e->block = n == 0 ? pkg : NULL;
        if (flags & 4)
            Stream_AddModel(e->def, resName, base, geomBase, ids);
    }

    if (compile || (flags & 4))
        gsys_free(geom);
    gsys_free(ids);
}
RE_HOOK(0x00431100, Model_LoadPackage);

// Quirk: a name of 16 or more characters is also compared with the byte after ModelDef.name.
ModelDef* __fastcall Model_Find(const char* name)
{
    s32 sum = 0;
    for (const char* p = name; *p != 0; p++)
        sum += (s8)*p;
    u16 index = g_ModelBuckets[sum % MODEL_BUCKETS];
    while (index != 0xffff) {
        const ModelDirEntry* e = &g_ModelDir[index];
        const char* defName = (const char*)e->def;
        s32 i = 0;
        while (i < 16 && name[i] != 0 && name[i] == defName[i])
            i++;
        if (name[i] == defName[i])
            return e->def;
        index = e->next;
    }
    return NULL;
}
RE_HOOK(0x00431A90, Model_Find);

// ---------------------------------------------------------------- instances

static ModelInstNode* InstNode(ModelInst* inst, u32 oneBased)
{
    return oneBased != 0 ? &inst->nodes[(s32)(oneBased - 1)] : NULL;
}

// An instance of def, or of the model `name` if def is NULL. Returns NULL if there is no such model.
ModelInst* __fastcall Model_CreateInst(const char* name, ModelDef* def)
{
    if (def == NULL) {
        def = Model_Find(name);
        if (def == NULL)
            return NULL;
    }
    ModelSkeleton* sk = def->skeleton;
    HalObject** src = def->lods[0]->objects;
    ModelInst* inst;
    if ((def->flags & MODELF_SIMPLE) && g_ModelSimpleNumFree > 0) {
        g_ModelSimpleNumFree--;
        inst = (ModelInst*)(g_ModelSimplePool + g_ModelSimpleFree[g_ModelSimpleNumFree] * SIMPLE_INST_SIZE);
        inst->flags = INSTF_POOLED;
        g_ModelSimpleUsed++;
    } else {
        inst = gsys_malloc(sk->numObjects * sizeof(HalObject) + (sk->numNodes + 1) * sizeof(ModelInstNode), 0);
        inst->flags = 0;
    }
    def->refCount++;
    inst->def = def;
    inst->lodDist = g_ModelLodDist;
    inst->lod = 0;
    inst->sphereSlot = 0;
    inst->room = 0xffff;
    inst->glowSlot = 0;
    inst->alpha = 0;

    HalObject* obj = (HalObject*)&inst->nodes[sk->numNodes];
    for (s32 i = 0; i < sk->numObjects; i++) {
        obj[i].flags = HALOBJ_UNLIT | HALOBJ_INSTANCE;
        obj[i].renderFlags = 0;
        obj[i].unk_18 = 0;
        obj[i].lights = NULL;
        obj[i].colour = 0xffffffff;
        hal_ClearObjectViewFlags(&obj[i]);
    }

    for (s32 i = 0; i < sk->numNodes; i++) {
        ModelInstNode* node = &inst->nodes[i];
        u32 links = sk->nodes[i].links;
        node->node.next = (HalNode*)InstNode(inst, links >> 24);
        node->node.prev = (HalNode*)InstNode(inst, (links >> 8) & 0xff);
        node->node.children = (HalNode*)InstNode(inst, links & 0xff);
        node->node.data = &node->draw;
        hal_MemCopy(&node->draw.local, &sk->nodes[i].node->draw.local, sizeof(HalMatrix));
        if (*src != NULL) {
            node->draw.objects = obj;
            do {
                obj->next = src[1] != NULL ? obj + 1 : NULL;
                obj->source = *src;
                obj->flags = (*src)->flags | HALOBJ_INSTANCE;
                obj->renderFlags = (*src)->renderFlags;
                src++;
                obj++;
            } while (*src != NULL);
        } else {
            node->draw.objects = NULL;
        }
        src++;
    }
    if (def->scrollSet != 0)
        FxScroll_AddInst(def, inst, def->scrollSet);
    return inst;
}
RE_HOOK(0x00431B60, Model_CreateInst);

// An instance with one node and one object, in the ModelSimpleInst at inst or, if that is NULL, in a new block.
ModelInst* __fastcall Model_InitSimpleInst(ModelDef* def, ModelInst* inst)
{
    if (inst == NULL)
        inst = gsys_malloc(SIMPLE_INST_SIZE, 0);
    HalObject* obj = SimpleObject(inst);
    inst->def = def;
    def->refCount++;
    inst->lodDist = g_ModelLodDist;
    inst->flags = INSTF_SINGLE;
    inst->lod = 0;
    inst->sphereSlot = 0;
    inst->room = 0xffff;
    inst->glowSlot = 0;
    inst->alpha = 0;
    ModelInstNode* node = &inst->nodes[0];
    node->node.children = NULL;
    node->node.prev = NULL;
    node->node.next = NULL;
    node->node.data = &node->draw;
    node->draw.objects = obj;
    obj->next = NULL;
    obj->source = def->lods[0]->objects[0];
    obj->flags = obj->source->flags | HALOBJ_UNLIT | HALOBJ_INSTANCE;
    obj->renderFlags = obj->source->renderFlags;
    obj->unk_18 = 0;
    obj->lights = NULL;
    obj->colour = 0xffffffff;
    hal_ClearObjectViewFlags(obj);
    if (inst->def->scrollSet != 0)
        FxScroll_AddInst(inst->def, inst, inst->def->scrollSet);
    return inst;
}
RE_HOOK(0x00431F20, Model_InitSimpleInst);

// The bytes that a copy of a package's object takes, its geometry without the vertices and normals included. In place, the word
// before the object says how far it is to the end of its polygons, and that much is copied. Made of the file, the object stands
// apart from its polygons: the copy gets the object, its one mesh and the polygons behind each other.
u32 Model_ObjectSize(const HalObject* object)
{
    if (MODELS_IN_PLACE)
        return ((const u32*)object)[-1];
    const HalMesh* mesh = object->prims;
    const u32* poly = mesh->polys;
    for (s32 n = (s32)mesh->numPolys; n > 0; n--)
        poly = (const u32*)((const u8*)poly + ((poly[1] >> 22) & 0xfc));
    return (u32)(sizeof(HalObject) + sizeof(HalMesh) + ((const u8*)poly - (const u8*)mesh->polys));
}

// copy: Model_ObjectSize bytes. Its mesh is that of the copy, its vertices and normals are the original's.
void Model_CopyObject(HalObject* copy, const HalObject* object)
{
    const u32 size = Model_ObjectSize(object);
    if (MODELS_IN_PLACE) {
        hal_MemCopy(copy, object, size);
        const uintptr_t delta = (uintptr_t)copy - (uintptr_t)object;
        HalMesh* mesh = (HalMesh*)((uintptr_t)copy->prims + delta);
        copy->prims = mesh;
        mesh->polys = (u32*)((uintptr_t)mesh->polys + delta);
        return;
    }
    const HalMesh* from = object->prims;
    HalMesh* mesh = (HalMesh*)(copy + 1);
    *copy = *object;
    *mesh = *from;
    copy->prims = mesh;
    mesh->polys = (u32*)(mesh + 1);
    memcpy(mesh->polys, from->polys, size - sizeof(HalObject) - sizeof(HalMesh));
}

// An instance of a model with one mesh, with a copy of the geometry that can be changed. Does not count as a reference.
// Quirk: unk_0a, alpha and unk_0e are not set.
ModelInst* __fastcall Model_CloneSingleInst(const char* name)
{
    ModelDef* def = Model_Find(name);
    if (def == NULL)
        return NULL;
    HalObject* src = def->lods[0]->objects[0];
    ModelInst* inst = gsys_malloc(Model_ObjectSize(src) + sizeof(ModelInst), 0);
    HalObject* obj = SimpleObject(inst);
    Model_CopyObject(obj, src);

    ModelInstNode* node = &inst->nodes[0];
    node->node.data = &node->draw;
    node->draw.objects = obj;
    inst->def = def;
    inst->lodDist = g_ModelLodDist;
    inst->flags = INSTF_CLONE | INSTF_SINGLE;
#ifdef RE_FIXES
    inst->room = 0xffff;
    inst->glowSlot = 0;
    inst->alpha = 0;
#endif
    inst->lod = 0;
    inst->sphereSlot = 0;
    node->node.children = NULL;
    node->node.prev = NULL;
    node->node.next = NULL;
    obj->next = NULL;
    obj->flags &= ~HALOBJ_CACHE;
    obj->unk_18 = 0;
    obj->lights = NULL;
    hal_ClearObjectViewFlags(obj);
    if (inst->def->scrollSet != 0)
        FxScroll_AddInst(inst->def, inst, inst->def->scrollSet);
    return inst;
}
RE_HOOK(0x00432000, Model_CloneSingleInst);

static u8* PolyColours(u32* poly)
{
    return (u8*)poly + ((poly[1] >> 10) & 0xfc);
}

static u32* NextPoly(u32* poly)
{
    return (u32*)((u8*)poly + ((poly[1] >> 22) & 0xfc));
}

static void ScaleColour(u8* dst, const u8* src, const s32* scale)
{
    for (s32 i = 0; i < 4; i++)
        dst[i] = (u8)((src[i] * scale[i]) >> 8);
}

// Sets the vertex colours of an instance from Model_CloneSingleInst to those of its model, times rgba.
// Quirk: the fourth corner of a quad gets the colour of the first.
void __fastcall Model_SetCloneColour(ModelInst* inst, const u8* rgba)
{
    s32 scale[4];
    for (s32 i = 0; i < 4; i++)
        scale[i] = (rgba[i] << 8) / 255;
    HalMesh* mesh = inst->nodes[0].draw.objects->prims;
    u32* dst = mesh->polys;
    s32 n = (s32)mesh->numPolys;
    u32* src = ((HalMesh*)inst->def->root->node.data->objects->prims)->polys;
    for (; n > 0; n--) {
        u32 offset = (dst[1] >> 10) & 0xfc;
        u8* d = (u8*)dst + offset;
        const u8* s = (const u8*)src + offset;
        ScaleColour(d, s, scale);
        if (*(u8*)dst & HALPOLY_DECAL) {
            ScaleColour(d + 4, s + 4, scale);
            ScaleColour(d + 8, s + 8, scale);
            if (*(u8*)dst & HALPOLY_QUAD)
#ifdef RE_FIXES
                ScaleColour(d + 12, s + 12, scale);
#else
                ScaleColour(d + 12, s, scale);
#endif
        }
        u32 size = (dst[1] >> 22) & 0xfc;
        dst = (u32*)((u8*)dst + size);
        src = (u32*)((u8*)src + size);
    }
}
RE_HOOK(0x004321B0, Model_SetCloneColour);

static void ReleaseSphere(ModelInst* inst)
{
    g_ModelSphereNumFree++;
    g_ModelSphereFree[g_ModelSphereNumFree] = inst->sphereSlot;
}

void __fastcall Model_FreeInst(ModelInst* inst)
{
    ModelDef* def = inst->def;
    if (def->scrollSet != 0)
        FxScroll_RemoveFromSet(def, inst, def->scrollSet);
    if (!(inst->flags & (INSTF_CLONE | INSTF_NOREF)) && !(def->flags & (MODELF_STREAMED | MODELF_KEEP))) {
        def->refCount--;
        if (def->refCount == 0)
            Model_UncacheDef(def);
    }
    if (inst->sphereSlot != 0)
        ReleaseSphere(inst);
    if (inst->flags & INSTF_COUNT_A)
        g_ModelCountA--;
    if (inst->flags & INSTF_COUNT_B)
        g_ModelCountB--;
    if (inst->flags & INSTF_POOLED) {
        g_ModelSimpleFree[g_ModelSimpleNumFree] = (u8)(((uintptr_t)inst - (uintptr_t)g_ModelSimplePool) / SIMPLE_INST_SIZE);
        g_ModelSimpleNumFree++;
        g_ModelSimpleUsed--;
    } else if (!(inst->flags & INSTF_SINGLE) || (inst->flags & INSTF_CLONE)) {
        gsys_free(inst);
    }
}
RE_HOOK(0x00432430, Model_FreeInst);

// Drops the display lists of a model; they are built again when it is drawn.
void __fastcall Model_UncacheDef(ModelDef* def)
{
    for (s32 l = 0; l < MODEL_NUM_LODS; l++) {
        ModelLod* lod = def->lods[l];
        if (lod == NULL)
            return;
        HalObject** p = lod->objects;
        for (s32 i = lod->numNodes; i > 0; i--, p++) {
            for (; *p != NULL; p++) {
                if ((*p)->flags & HALOBJ_CACHED) {
                    hal_UncacheObject(*p);
                    (*p)->flags |= HALOBJ_CACHE;
                }
            }
        }
    }
}
RE_HOOK(0x00432550, Model_UncacheDef);

// NULL: all models without MODELF_KEEP.
void __fastcall Model_Uncache(ModelInst* inst)
{
    if (inst != NULL) {
        Model_UncacheDef(inst->def);
        return;
    }
    for (s32 i = 0; i < MODEL_BUCKETS; i++) {
        for (u32 index = g_ModelBuckets[i]; index != 0xffff; index = g_ModelDir[index].next) {
            ModelDef* def = g_ModelDir[index].def;
            if (!(def->flags & MODELF_KEEP))
                Model_UncacheDef(def);
        }
    }
}
RE_HOOK(0x004325E0, Model_Uncache);

// As Model_Find, but only a model with one node and one object.
ModelDef* __fastcall Model_FindSimple(const char* name)
{
    ModelDef* def = Model_Find(name);
    return def != NULL && (def->flags & MODELF_SIMPLE) ? def : NULL;
}
RE_HOOK(0x00432660, Model_FindSimple);

void __fastcall Model_SetLod(ModelInst* inst, s32 lod)
{
    ModelLod* list = inst->def->lods[lod];
    ModelSkeleton* sk = inst->def->skeleton;
    if (list == NULL || list->numObjects > sk->numObjects || (inst->flags & INSTF_SHADOW))
        return;
    HalObject** src = list->objects;
    HalObject* obj = (HalObject*)&inst->nodes[sk->numNodes];
    s32 numNodes = sk->numNodes;
    for (s32 i = 0; i < numNodes; i++) {
        if (*src != NULL) {
            inst->nodes[i].draw.objects = obj;
            do {
                obj->next = src[1] != NULL ? obj + 1 : NULL;
                obj->source = *src;
                src++;
                obj++;
            } while (*src != NULL);
        } else {
            inst->nodes[i].draw.objects = NULL;
        }
        src++;
    }
    inst->lod = (u8)lod;
}
RE_HOOK(0x00432740, Model_SetLod);

// Shows the model's shadow object in place of the model. Returns 0 if it has none.
u8 __fastcall Model_ShowShadow(ModelInst* inst)
{
    ModelDef* def = inst->def;
    if (def->lods[4] == NULL)
        return 0;
    HalObject* obj = (HalObject*)&inst->nodes[def->skeleton->numNodes];
    obj->next = NULL;
    obj->source = def->lods[4]->objects[0];
    inst->flags |= INSTF_SHADOW;
    inst->nodes[0].draw.objects = obj;
    inst->nodes[0].node.children = NULL;
    return 1;
}
RE_HOOK(0x004327E0, Model_ShowShadow);

// ---------------------------------------------------------------- drawing

static s32 SphereInPlane(const f32* plane, f32 x, f32 y, f32 z, f32 radius)
{
    return z * plane[2] + y * plane[1] + x * plane[0] + plane[3] + radius >= 0.0f;
}

static s32 SphereVisible(const ModelCamera* c, f32 x, f32 y, f32 z, f32 radius)
{
    const f32* front = c->planes[4];
    return SphereInPlane(front, x, y, z, radius)
        && (c->pos.z - z) * front[2] + (c->pos.y - y) * front[1] + (c->pos.x - x) * front[0] + radius >= 0.0f
        && SphereInPlane(c->planes[3], x, y, z, radius)
        && SphereInPlane(c->planes[1], x, y, z, radius)
        && SphereInPlane(c->planes[0], x, y, z, radius)
        && SphereInPlane(c->planes[2], x, y, z, radius);
}

// A bit for each view that sees the instance. pos: NULL for where the instance is. dist2Out gets the squared distance to
// the last camera that was looked at, if any view sees it. Gives back the instance's bounding sphere.
u32 __fastcall Model_GetVisibleViews(ModelView* views, ModelInst* inst, const HalVec3* pos, f32 radius, f32* dist2Out)
{
    u32 mask = 0;
    f32 dist2 = 0.0f;
    Model_FreeSphere(inst);
    HalVec3 p = pos != NULL ? *pos : inst->nodes[0].draw.local.t;
    for (s32 i = 0; i < 2; i++) {
        const ModelCamera* c = views[i].camera;
        if (c == NULL)
            break;
        if (g_LevelHasRooms ? !Room_InstVisible(inst, pos, radius) : !SphereVisible(c, p.x, p.y, p.z, radius))
            continue;
        f32 dx = p.x - c->pos.x;
        f32 dy = p.y - c->pos.y;
        f32 dz = p.z - c->pos.z;
        dist2 = hal_Rounded(dx * dx + dy * dy + dz * dz);
        if (!(inst->flags & INSTF_FADE) || !(dist2 > inst->lodDist[4]))
            mask |= 1 << i;
    }
    if (mask != 0 && dist2Out != NULL)
        *dist2Out = dist2;
    return mask;
}
RE_HOOK(0x00432850, Model_GetVisibleViews);

u32 __fastcall Model_SphereVisibleViews(ModelView* views, const HalVec3* pos, f32 radius)
{
    u32 mask = 0;
    HalVec3 p = *pos;
    for (s32 i = 0; i < 2; i++) {
        if (views[i].camera == NULL)
            break;
        if (SphereVisible(views[i].camera, p.x, p.y, p.z, radius))
            mask |= 1 << i;
    }
    return mask;
}
RE_HOOK(0x00432B40, Model_SphereVisibleViews);

static void SelectLod(ModelInst* inst, f32 dist2)
{
    s32 numLods = inst->def->numLods;
    if (numLods <= 0)
        return;
    s32 lod = 0;
    while (lod < numLods && !(inst->lodDist[lod] > dist2))
        lod++;
    if (lod != inst->lod) {
        inst->lod = (u8)lod;
        Model_SetLod(inst, lod);
    }
}

// Puts the instance on a draw list of the views that see it. Returns 0 if none does.
u8 __fastcall Model_Draw(ModelView* views, ModelInst* inst, const HalVec3* pos, f32 radius, s32 list)
{
    f32 dist2;
    u32 mask = Model_GetVisibleViews(views, inst, pos, radius, &dist2);
    if (mask == 0)
        return 0;
    SelectLod(inst, dist2);
    if (inst->flags & INSTF_FADE)
        Model_Fade(inst, dist2);
    Model_Link(views, inst, mask, list);
    return 1;
}
RE_HOOK(0x00432D10, Model_Draw);

// Opaque up to lodDist[3], gone at lodDist[4]. Becomes more opaque by at most 0x30 a call.
void __thiscall Model_Fade(ModelInst* inst, f32 dist2)
{
    f32 nearDist = inst->lodDist[3];
    f32 farDist = inst->lodDist[4];
    u8 alpha;
    if (dist2 > farDist)
        alpha = 0;
    else if (dist2 < nearDist)
        alpha = 0xff;
    else
        alpha = 0xff - (u8)(s32)((dist2 - nearDist) * 255.0f / (farDist - nearDist));
    if (alpha == inst->alpha)
        return;
    if (alpha > inst->alpha && alpha - inst->alpha > 0x30)
        alpha = inst->alpha + 0x30;
    inst->alpha = alpha;

    u32 set = HALOBJR_COLOUR;
    u32 keep = ~(u32)(HALOBJR_COLOUR | HALOBJR_LATE);
    if (alpha != 0xff) {
        set = HALOBJR_COLOUR | HALOBJR_LATE;
        keep = ~(u32)HALOBJR_COLOUR;
    }
    s32 numNodes = inst->def->skeleton->numNodes;
    for (s32 i = 0; i < numNodes; i++) {
        for (HalObject* o = inst->nodes[i].draw.objects; o != NULL; o = o->next) {
            ((u8*)&o->colour)[3] = alpha;
            o->renderFlags = (o->renderFlags & keep) | set;
        }
    }
}
RE_HOOK(0x00432DE0, Model_Fade);

// Draws the instance at frame. It is scaled by `scale`, plus distScale at a distance of 500 or more.
u8 __fastcall Model_DrawFrame(ModelView* views, ModelInst* inst, const ObjFrame* frame, f32 scale, f32 distScale,
                              s32 list)
{
    f32 dist2;
    u32 mask = Model_GetVisibleViews(views, inst, &frame->pos, (scale + distScale) * inst->def->drawScale, &dist2);
    if (mask == 0)
        return 0;
    SelectLod(inst, dist2);
    if (inst->flags & INSTF_FADE)
        Model_Fade(inst, dist2);
    long double k = sqrtl(dist2) * 0.002f;
    long double add = k > 1.0f ? (long double)distScale : k * distScale;
    Frame_ToMatrix(&inst->nodes[0].draw.local, frame, hal_Rounded(add + scale));
    Model_Link(views, inst, mask, list);
    return 1;
}
RE_HOOK(0x00432F10, Model_DrawFrame);

// Quirk: the instance goes on the list of every view up to the highest one in viewMask, and it has only one link: on
// two lists, the first continues with the second.
void __fastcall Model_Link(ModelView* views, ModelInst* inst, u32 viewMask, s32 list)
{
    if (inst->def->flags & MODELF_STREAMED) {
        inst->def->drawCount++;
        if (!(inst->def->flags & MODELF_LOADED)) {
            inst->flags &= 0x7fff;
            inst->alpha = 0;
            return;
        }
        if (!(inst->flags & INSTF_APPEARED)) {
            inst->flags |= INSTF_APPEARED;
            inst->alpha = 10;
            Model_SetAlpha(inst, 0);
        }
        if (!(inst->flags & INSTF_FADE) && inst->alpha < 0xff)
            Model_SetAlpha(inst, 0xff);
    }
    HalNode* node = &inst->nodes[0].node;
    for (s32 mask = (s32)viewMask; mask != 0; mask >>= 1, views++) {
        node->next = views->lists[list];
        views->lists[list] = node;
    }
}
RE_HOOK(0x00433040, Model_Link);

void __fastcall Model_FreeSphere(ModelInst* inst)
{
    if (inst->sphereSlot != 0 && !(inst->flags & INSTF_KEEPSPHERE)) {
        ReleaseSphere(inst);
        inst->sphereSlot = 0;
    }
}
RE_HOOK(0x00433100, Model_FreeSphere);

// ---------------------------------------------------------------- named parts

// Up to 8 characters.
ModelInstNode* __fastcall Model_GetNode(ModelInst* inst, const char* name, ModelNode** defNode)
{
    const ModelNodeName* n = inst->def->nodeNames;
    if (n == NULL)
        return NULL;
    for (; n->name[0] != 0; n++) {
        for (s32 i = 0; i < 9 && n->name[i] == name[i]; i++) {
            if (name[i] == 0) {
                if (defNode != NULL)
                    *defNode = inst->def->skeleton->nodes[n->node].node;
                return &inst->nodes[n->node];
            }
        }
    }
    return NULL;
}
RE_HOOK(0x00433140, Model_GetNode);

// Up to 6 characters. object gets the instance's object, NULL if the current level of detail does not have it.
ModelObjectName* __fastcall Model_GetObject(ModelInst* inst, const char* name, HalObject** object)
{
    ModelObjectName* n = inst->def->objectNames;
    if (n == NULL)
        return NULL;
    for (; n->object != NULL; n++) {
        for (u32 i = 0; i < 7 && n->name[i] == name[i]; i++) {
            if (name[i] == 0) {
                if (object != NULL)
                    *object = Model_FindInstObject(&inst->nodes[0].node, n->object);
                return n;
            }
        }
    }
    return NULL;
}
RE_HOOK(0x004331E0, Model_GetObject);

HalObject* __fastcall Model_FindInstObject(HalNode* node, const HalObject* source)
{
    for (; node != NULL; node = node->next) {
        for (HalObject* o = node->data->objects; o != NULL; o = o->next) {
            if (o->source == source)
                return o;
        }
        if (node->children != NULL) {
            HalObject* o = Model_FindInstObject(node->children, source);
            if (o != NULL)
                return o;
        }
    }
    return NULL;
}
RE_HOOK(0x00433260, Model_FindInstObject);

// The matrix of a node in world space. It is made in `last` if that is not NULL and the node has a parent, else in one of
// the two at scratch; a node without a parent has its own.
static const HalMatrix* NodeMatrix(const ModelInstNode* node, HalMatrix* scratch, HalMatrix* last)
{
    const HalMatrix* m = &node->draw.local;
    u32 n = 0;
    for (const ModelInstNode* p = (const ModelInstNode*)node->node.prev; p != NULL;
         p = (const ModelInstNode*)p->node.prev) {
        HalMatrix* out = p->node.prev == NULL && last != NULL ? last : &scratch[++n & 1];
        hal_MtxMul(&p->draw.local, m, out);
        m = out;
    }
    return m;
}

void __fastcall Model_GetNodeMatrix(HalMatrix* out, const ModelInstNode* node)
{
    HalMatrix scratch[2];
    if (node->node.prev == NULL)
        hal_MemCopy(out, &node->draw.local, sizeof(HalMatrix));
    else
        NodeMatrix(node, scratch, out);
}
RE_HOOK(0x004332B0, Model_GetNodeMatrix);

// Where the node's pivot is in the world.
void __fastcall Model_GetNodePivot(HalVec3* out, const ModelInstNode* node, const ModelNode* defNode)
{
    HalMatrix m;
    Model_GetNodeMatrix(&m, node);
    if (defNode->flags & 1)
        hal_MtxTransformPoint(&m, &defNode->pivot, out);
    else
        *out = m.t;
}
RE_HOOK(0x00433340, Model_GetNodePivot);

f32 __fastcall Model_GetRadius(const ModelInst* inst)
{
    return inst->def->radius;
}
RE_HOOK(0x004333B0, Model_GetRadius);

// Of all objects in the instance's model, or of `objects` if inst is NULL.
void __fastcall Model_SetFlags(ModelInst* inst, HalObject* objects, u32 set1, u32 clear1, u32 set2, u32 clear2)
{
    if (inst != NULL)
        Model_SetNodeFlags(&inst->def->root->node, set1, clear1, set2, clear2);
    else
        Model_SetObjectFlags(objects, set1, clear1, set2, clear2);
}
RE_HOOK(0x004333D0, Model_SetFlags);

// from: 0xffff for all materials.
void __fastcall Model_ReplaceMaterial(HalObject* object, u16 from, u16 to)
{
    for (HalMesh* mesh = object->prims; mesh != NULL; mesh = mesh->next) {
        u32* poly = mesh->polys;
        for (s32 n = (s32)mesh->numPolys; n > 0; n--) {
            if (from == 0xffff || (poly[2] >> 16) == from)
                poly[2] = (u32)to << 16 | (poly[2] & 0xffff);
            poly = NextPoly(poly);
        }
    }
}
RE_HOOK(0x00433440, Model_ReplaceMaterial);

static ObjFrame* LocatorFrames(ModelLocator* l)
{
    return (ObjFrame*)(l + 1);
}

static ModelLocator* NextGroup(ModelLocator* l)
{
    return (ModelLocator*)(LocatorFrames(l) + l->count);
}

// Quirk: a name of 6 characters only fits if its terminator equals the node number, so on node 0.
static s32 LocatorNameIs(const ModelLocator* l, const char* name)
{
    const char* groupName = (const char*)l;
    s32 i = 0;
    while (i < 6 && name[i] != 0 && name[i] == groupName[i])
        i++;
    return name[i] == 0 && groupName[i] == 0;
}

static ModelLocator* FindGroup(ModelInst* inst, const char* name, s32* index)
{
    s32 n = 0;
    for (ModelLocator* l = inst->def->locators; l->name[0] != 0; l = NextGroup(l), n++) {
        if (LocatorNameIs(l, name)) {
            *index = n;
            return l;
        }
    }
    *index = -1;
    return NULL;
}

// How many frames the group `name` has. group (may be NULL) gets its index, -1 if there is none.
u32 __fastcall Model_CountLocators(ModelInst* inst, const char* name, s32* group)
{
    s32 index;
    ModelLocator* l = FindGroup(inst, name, &index);
    if (group != NULL)
        *group = index;
    return l != NULL ? l->count : 0;
}
RE_HOOK(0x004334D0, Model_CountLocators);

// Frame n of a group in world space; n past the end gives the last.
static void LocatorToWorld(ModelInst* inst, ModelLocator* l, s32 n, ObjFrame* out, HalMatrix* mtx, s32 mtxValid)
{
    HalMatrix scratch[2];
    const ObjFrame* f = &LocatorFrames(l)[n < l->count ? n : l->count - 1];
    const HalMatrix* m;
    if (mtx != NULL && mtxValid != 0) {
        m = mtx;
    } else {
        const ModelInstNode* node = &inst->nodes[l->node];
        if (node->node.prev == NULL && mtx != NULL) {
            hal_MemCopy(mtx, &node->draw.local, sizeof(HalMatrix));
            m = mtx;
        } else {
            m = NodeMatrix(node, scratch, mtx);
        }
    }
    hal_MtxTransformPoint(m, &f->pos, &out->pos);
    hal_MtxRotateVector(m, &f->fwd, &out->fwd);
    hal_VecNormalize(&out->fwd);
    hal_MtxRotateVector(m, &f->up, &out->up);
    hal_VecNormalize(&out->up);
}

// mtx (may be NULL) receives the node's matrix, or gives it if mtxValid is set. Returns 0 if there is no such group.
s32 __fastcall Model_GetLocatorFrame(ModelInst* inst, const char* name, s32 n, ObjFrame* out, HalMatrix* mtx,
                                     s32 mtxValid)
{
    s32 index;
    ModelLocator* l = FindGroup(inst, name, &index);
    if (l == NULL)
        return 0;
    LocatorToWorld(inst, l, n, out, mtx, mtxValid);
    return 1;
}
RE_HOOK(0x00433570, Model_GetLocatorFrame);

// As Model_GetLocatorFrame. With a name, *group gets the group's index; without one, *group says which group.
s32 __fastcall Model_GetLocatorFrameEx(ModelInst* inst, const char* name, s32 n, s32* group, ObjFrame* out,
                                       HalMatrix* mtx, s32 mtxValid)
{
    ModelLocator* l;
    s32 index;
    if (name == NULL) {
        l = inst->def->locators;
        for (s32 i = *group; i > 0; i--)
            l = NextGroup(l);
    } else {
        l = FindGroup(inst, name, &index);
        if (l == NULL)
            return 0;
    }
    LocatorToWorld(inst, l, n, out, mtx, mtxValid);
    if (name != NULL)
        *group = index;
    return 1;
}
RE_HOOK(0x00433730, Model_GetLocatorFrameEx);

// Frame n of a group in the space of its node, or NULL. n is not checked.
ObjFrame* __fastcall Model_GetLocator(ModelInst* inst, const char* name, s32 n)
{
    s32 index;
    ModelLocator* l = FindGroup(inst, name, &index);
    return l != NULL ? &LocatorFrames(l)[n] : NULL;
}
RE_HOOK(0x00433980, Model_GetLocator);

static u8 SetLocatorIter(ModelLocatorIter* it, ModelLocator* l)
{
    if (l == NULL || l->name[0] == 0) {
        it->next = NULL;
        it->name[0] = 0;
        it->count = 0;
        return 0;
    }
    strcpy((char*)it, (const char*)l);
    it->count = l->count;
    it->next = NextGroup(l);
    return 1;
}

u8 __fastcall Model_FirstLocator(ModelInst* inst, ModelLocatorIter* it)
{
    return SetLocatorIter(it, inst->def->locators);
}
RE_HOOK(0x00433A10, Model_FirstLocator);

u8 __fastcall Model_NextLocator(ModelLocatorIter* it)
{
    return SetLocatorIter(it, it->next);
}
RE_HOOK(0x00433A90, Model_NextLocator);

// ---------------------------------------------------------------- objects and nodes of a package

// set1, clear1: HalObject.flags; set2, clear2: HalObject.renderFlags.
void __fastcall Model_SetObjectFlags(HalObject* object, u32 set1, u32 clear1, u32 set2, u32 clear2)
{
    for (; object != NULL; object = object->next) {
        object->flags = (object->flags & ~clear1) | set1;
        object->renderFlags = (object->renderFlags & ~clear2) | set2;
    }
}
RE_HOOK(0x00433B10, Model_SetObjectFlags);

void __fastcall Model_SetNodeFlags(HalNode* node, u32 set1, u32 clear1, u32 set2, u32 clear2)
{
    for (; node != NULL; node = node->next) {
        if (node->data->objects != NULL)
            Model_SetObjectFlags(node->data->objects, set1, clear1, set2, clear2);
        if (node->children != NULL)
            Model_SetNodeFlags(node->children, set1, clear1, set2, clear2);
    }
}
RE_HOOK(0x00433B60, Model_SetNodeFlags);

// Turns the offsets in objects into pointers and the package's material numbers into material ids. Named objects have
// their geometry at base, the others at geomBase. The word before an object, the offset of its end, becomes its size;
// only objects used in place have it.
void __fastcall Model_RelocObjects(HalObject* object, uintptr_t base, uintptr_t geomBase, const u16* materials,
                                   ModelObjectName* names, u8 lit)
{
    for (; object != NULL; object = object->next) {
        uintptr_t geom = IsNamedObject(names, object) ? base : geomBase;
        if (MODELS_IN_PLACE)
            ((u32*)object)[-1] += (u32)(base - (uintptr_t)object);
        hal_ClearObjectViewFlags(object);
        object->flags |= HALOBJ_UNLIT | HALOBJ_CACHE;
        object->renderFlags &= ~HALOBJR_NO_VIEW_LIGHTS;
        if (object->next != NULL)
            RELOC(object->next, base);
        if (object->prims != NULL)
            RELOC(object->prims, geom);
        for (HalMesh* mesh = object->prims; mesh != NULL; mesh = mesh->next) {
            if (mesh->next != NULL)
                RELOC(mesh->next, geom);
            if (mesh->unk_04 != 0)
                mesh->unk_04 = (__typeof__(mesh->unk_04))((uintptr_t)mesh->unk_04 + geom);
            if (mesh->polys == NULL || materials == NULL)
                continue;
            RELOC(mesh->polys, geom);
            u32* poly = mesh->polys;
            for (u32 i = 0; i < mesh->numPolys; i++) {
                u32 kind = poly[2] & 0xf;
                u16 id = 0xffff;
                if (kind == 1)
                    id = g_ModelChromeMaterial;
                else if (kind == 2)
                    id = g_ModelEnvMaterial;
                if (id == 0xffff)
                    id = materials[poly[2] >> 16];
                poly[2] = (u32)id << 16;
                if (lit)
                    poly[0] |= HALPOLY_LIT;
                poly = NextPoly(poly);
            }
        }
        if (object->verts != NULL)
            RELOC(object->verts, geom);
        if (object->normals != NULL)
            RELOC(object->normals, geom);
    }
}
RE_HOOK(0x00433BD0, Model_RelocObjects);

static void SnapToZero(f32* v)
{
    if (*v < 1e-5f && *v > -1e-5f)
        *v = 0.0f;
}

// Also makes the nodes' matrices: rotation and scale about the pivot, then the offset.
void __fastcall Model_RelocNodes(ModelNode* node, uintptr_t base, uintptr_t geomBase, const u16* materials,
                                 ModelObjectName* names, u8 lit)
{
    for (; node != NULL; node = (ModelNode*)node->node.next) {
        if (node->node.next != NULL)
            RELOC(node->node.next, base);
        if (node->node.prev != NULL)
            RELOC(node->node.prev, base);
        if (node->node.children != NULL)
            RELOC(node->node.children, base);
        if (node->node.data != NULL)
            RELOC(node->node.data, base);
        if (node->draw.objects != NULL) {
            RELOC(node->draw.objects, base);
            Model_RelocObjects(node->draw.objects, base, geomBase, materials, names, lit);
        }
        if (node->node.children != NULL)
            Model_RelocNodes((ModelNode*)node->node.children, base, geomBase, materials, names, lit);

        HalMatrix* m = &node->draw.local;
        hal_MtxIdentity(m);
        if (node->flags & 1)
            hal_MtxAddTranslation(m, -node->pivot.x, -node->pivot.y, -node->pivot.z);
        if (node->flags & 2)
            hal_MtxPreScale(m, node->scale.x, node->scale.y, node->scale.z);
        if (node->flags & 4)
            hal_MtxMulQuat(m, &node->rot);
        if ((node->flags & 8) && (node->flags & 1)) {
            SnapToZero(&node->offset.x);
            SnapToZero(&node->offset.y);
            SnapToZero(&node->offset.z);
            hal_MtxAddTranslation(m, node->pivot.x + node->offset.x, node->pivot.y + node->offset.y,
                                  node->pivot.z + node->offset.z);
        } else if (node->flags & 8) {
            hal_MtxAddTranslation(m, node->offset.x, node->offset.y, node->offset.z);
        } else if (node->flags & 1) {
            hal_MtxAddTranslation(m, node->pivot.x, node->pivot.y, node->pivot.z);
        }
    }
}
RE_HOOK(0x00433DD0, Model_RelocNodes);

static void TintColour(u8* c, const f32* tint)
{
    for (s32 i = 0; i < 3; i++) {
        long double v = (long double)c[i] * tint[i];
        if (!(v >= 0.0f))
            v = 0.0f;
        else if (!(v < 256.0f))
            v = 255.0f;
        c[i] = (u8)(s32)v;
    }
}

void __fastcall Model_TintObjects(HalObject* object, const f32* tint)
{
    for (; object != NULL; object = object->next) {
        for (HalMesh* mesh = object->prims; mesh != NULL; mesh = mesh->next) {
            u32* poly = mesh->polys;
            if (poly == NULL)
                continue;
            for (u32 i = 0; i < mesh->numPolys; i++) {
                u8* c = PolyColours(poly);
                TintColour(c, tint);
                if (*(u8*)poly & HALPOLY_DECAL) {
                    TintColour(c + 4, tint);
                    TintColour(c + 8, tint);
                    if (*(u8*)poly & HALPOLY_QUAD)
                        TintColour(c + 12, tint);
                }
                poly = NextPoly(poly);
            }
        }
    }
}
RE_HOOK(0x00434020, Model_TintObjects);

void __fastcall Model_TintNodes(HalNode* node, const f32* tint)
{
    for (; node != NULL; node = node->next) {
        if (node->data->objects != NULL)
            Model_TintObjects(node->data->objects, tint);
        if (node->children != NULL)
            Model_TintNodes(node->children, tint);
    }
}
RE_HOOK(0x00434640, Model_TintNodes);

// Objects named eng... (engines) or glw... (glows) are not lit, in any level of detail.
void __fastcall Model_MarkGlows(ModelDef* def)
{
    for (const ModelObjectName* n = def->objectNames; n->object != NULL; n++) {
        if (memcmp(n->name, "eng", 3) != 0 && memcmp(n->name, "glw", 3) != 0)
            continue;
        const ModelLod* lod = def->lods[0];
        s32 i = 0;
        for (s32 group = 0; group < lod->numNodes; group++, i++) {
            while (lod->objects[i] != NULL && lod->objects[i] != n->object)
                i++;
            if (lod->objects[i] != n->object)
                continue;
            lod->objects[i]->flags |= HALOBJ_UNLIT;
            for (s32 l = 1; l < MODEL_NUM_LODS; l++) {
                if (def->lods[l] == NULL)
                    continue;
#ifdef RE_FIXES
                // A level of detail can have fewer objects (ccs in level 8): the original goes past the end of its list.
                if (i >= def->lods[l]->numObjects + def->lods[l]->numNodes)
                    continue;
#endif
                if (def->lods[l]->objects[i] != NULL)
                    def->lods[l]->objects[i]->flags |= HALOBJ_UNLIT;
            }
            break;
        }
    }
}
RE_HOOK(0x00434690, Model_MarkGlows);
