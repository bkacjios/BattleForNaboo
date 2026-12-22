// The searchlight towers.
#include <math.h>
#include <string.h>
#include "re/hook.h"
#include "main/frame.h"
#include "main/glows.h"
#include "main/light_set.h"
#include "main/random.h"
#include "main/searchlight.h"
#include "main/sfx.h"
#include "musyx/lib.h"
#include "world/l3d.h"

#define g_FadingList        RE_GLOBAL(0x005430D0, ObjId)
#define g_HitList           RE_GLOBAL(0x005430EC, ObjId)
#define g_PlayerObjIds      RE_ARRAY(0x0054C708, u32)

RE_FUNC(0x0045A8E0, void, __fastcall, Shade_Sample, (u8* shade, const HalVec3* pos, u16 sector));
RE_FUNC(0x00459810, void, __fastcall, Model_SetColor, (ModelInst* inst, const u8* color));
RE_FUNC(0x004684A0, void, __fastcall, Node_WorldMatrix, (HalMatrix* out, const ModelInstNode* node));
RE_FUNC(0x004739C0, u8, __fastcall, Ground_HitSegment, (const HalVec3* pos, const HalVec3* move, void* hit, u32 flags));
RE_FUNC(0x004DA8E0, void, __fastcall, Sfx_Unk_4DA8E0,
        (const HalVec3* pos, u32 kind, f32 a, u32 b, f32 c, f32 d));
RE_FUNC(0x004DAA00, void, __fastcall, Sfx_Unk_4DAA00,
        (const HalVec3* pos, u32 kind, f32 size, s32 count, f32 a, f32 b, f32 low, f32 range, f32 c, f32 d, f32 life,
         f32 life5, u32 e, u32 f, u32 g));
RE_FUNC(0x004D9DA0, void, __fastcall, Sfx_Unk_4D9DA0,
        (const u8* at, u32 kind, f32 a, f32 b, f32 c, f32 d, u32 sector, f32 e));

// The level record: the head of a LevelActor, then from +68 the swing of the two joints.
typedef struct SearchlightDef {
    u8 actor[0x68];                 // LevelActor
    f32 low1, size1, period1;       // +68
    u32 random1;                    // +74
    f32 low2, size2, period2;       // +78
    u32 random2;                    // +84
    u32 range;                      // +88 of its light
} SearchlightDef;
_Static_assert(__builtin_offsetof(SearchlightDef, low1) == 0x68, "SearchlightDef");

typedef struct SearchlightMem {
    ModelInst* inst;
    SearchlightDef* def;            // +04
    f32 radius;                     // +08
    f32 scale;                      // +0c
    ObjFrame frame;                 // +10
    HalVec3 velocity;               // +34
    const ModelNode* nodeDef1;      // +40 "rot0"
    ModelInstNode* node1;           // +44
    u8 up1;                         // +48
    u8 unk_49[3];
    const ModelNode* nodeDef2;      // +4c "rot1"
    ModelInstNode* node2;           // +50
    u8 up2;                         // +54
    u8 unk_55[3];
    f32 time1, time2;               // +58
    f32 flicker;                    // +60 seconds until the beam is measured again
    f32 length;                     // +64 of the beam
    f32 brightness;                 // +68
    f32 target;                     // +6c
    u8 emitter[0x48];               // +70 SND_EMITTER
    u8 sounding;                    // +b8
} SearchlightMem;
_Static_assert(__builtin_offsetof(SearchlightMem, sounding) == 0xb8, "SearchlightMem");

static LevelActor* ActorOf(SearchlightDef* def)
{
    return (LevelActor*)def;
}

static HalMatrix* NodeMatrix(ModelInstNode* node)
{
    return (HalMatrix*)(*(u8**)((u8*)node + 0xC) + 4);
}

// The matrix a node has in the model.
static void ResetNode(ModelInstNode* node, const ModelNode* def)
{
    memcpy(NodeMatrix(node), (const u8*)def + 0x14, sizeof(HalMatrix));
}

// Explosion, smoke and debris. The last two parameters are pushed by the caller and not read.
void __fastcall Searchlight_Explode(const HalVec3* pos, ModelInst* inst, u32 unused1, u32 unused2)
{
    (void)unused1;
    (void)unused2;
    HalVec3 centre = *(const HalVec3*)Model_GetBoundingSphere(inst);
    Sfx_Unk_4DA8E0(&centre, 7, 5.0f, 0xE, 0.1f, 0.2f);
    Sfx_SpawnSmokeEmitter(pos, 0xFFFF, 3.5f, 4.2f, 2.0f, 3.0f);
    Sfx_Unk_4DAA00(pos, 6, 2.0f, 10, 10.0f, 5.0f, 2.0f, 1.0f, 5.0f, 2.0f, 20.0f, 8.0f, 0x14, 0x32, inst->unk_0e);
}
RE_HOOK(0x004F01B0, Searchlight_Explode);

// Sparks where a shot struck.
void __fastcall Searchlight_Sparks(GameObj* obj, const u8* hit)
{
    if (hit != NULL) {
        const ModelInst* inst = obj->inst;
        Sfx_Unk_4D9DA0(hit + 4, 0, 0.8f, 1.0f, 2.0f, 0.5f, inst->unk_0e, 25.0f);
    }
}
RE_HOOK(0x004F0290, Searchlight_Sparks);

// Measures the beam against the ground and lights where it ends.
void __thiscall Searchlight_Aim(SearchlightMem* m, f32 dt)
{
    m->flicker = m->flicker - dt;
    HalMatrix world;
    ObjFrame beam;
    Node_WorldMatrix(&world, m->node2);
    Frame_FromMatrix(&beam, &world);
    // Quirk: the timer is meant to space the measurements out, but only a value of exactly zero skips one.
    if (m->flicker != 0.0f) {
        HalVec3 move;
        move.x = (f32)((long double)beam.fwd.x * 100.0f);
        move.y = (f32)((long double)beam.fwd.y * 100.0f);
        move.z = (f32)((long double)beam.fwd.z * 100.0f);
        u8 hit[0x34];
        if (Ground_HitSegment(&beam.pos, &move, hit, 0xFF)) {
            f32 share = *(const f32*)(hit + 0x1C);
            m->length = *(const f32*)(hit + 0x20);
            m->target = (f32)(1.0f - (long double)share * 0.5f);
        } else {
            m->length = 100.0f;
            m->target = 0.0f;
        }
        m->flicker = (f32)((long double)Random_Float() * 0.5f + 0.5f);
    }
    HalVec3 point;
    point.x = (f32)((long double)m->length * beam.fwd.x + beam.pos.x);
    point.y = (f32)((long double)beam.fwd.y * m->length + beam.pos.y);
    point.z = (f32)((long double)beam.fwd.z * m->length + beam.pos.z);
    if (m->brightness != m->target) {
        f32 gap = (f32)fabsl((long double)m->brightness - m->target);
        f32 step = dt > gap ? gap : dt;
        if (m->brightness > m->target)
            step = -step;
        m->brightness = step + m->brightness;
    }
    u8 c = (u8)(s32)((long double)m->brightness * 255.0f);
    u32 color = c * 0x010101u;
    LightSet_AddSteady(&point, &color, *(const f32*)&m->def->range, 0xFFFF, 0x10, 0.7f);
}
RE_HOOK(0x004F02E0, Searchlight_Aim);

// Turns a node about one of its axes, around its pivot.
void __fastcall Searchlight_TurnNode(const ModelNode* def, ModelInstNode* node, f32 angle, u32 axis)
{
    HalMatrix turn, out;
    hal_MtxIdentity(&turn);
    if (def->flags & 1)
        hal_MtxAddTranslation(&turn, -def->pivot.x, -def->pivot.y, -def->pivot.z);
    if (axis == 0)
        hal_MtxRotateX(&turn, angle);
    else if (axis == 1)
        hal_MtxRotateY(&turn, angle);
    else if (axis == 2)
        hal_MtxRotateZ(&turn, angle);
    if (def->flags & 1)
        hal_MtxAddTranslation(&turn, def->pivot.x, def->pivot.y, def->pivot.z);
    hal_MtxMul(NodeMatrix(node), &turn, &out);
    *NodeMatrix(node) = out;
}
RE_HOOK(0x004F0510, Searchlight_TurnNode);

// The eased swing of a joint, 0 to 1 and back, advancing its time.
static long double Swing(f32* time, f32 period, u8* up)
{
    long double u = (long double)*time / period;
    long double s = (3.0f - (u + u)) * u * u;
    if (s > 1.0f)
        s = 1.0f;
    u8 rising = *up;
    if (!rising)
        s = 1.0f - s;
    if (!(*time < period)) {
        *time = 0.0f;
        *up = rising == 0;
    }
    return s;
}

static void Update(GameObj* obj, SearchlightMem* m, const f32* dt)
{
    const SearchlightDef* def = m->def;
    m->time2 = (f32)((long double)m->time2 + *dt);
    ResetNode(m->node2, m->nodeDef2);
    long double s = Swing(&m->time2, def->period2, &m->up2);
    Searchlight_TurnNode(m->nodeDef2, m->node2, (f32)(s * def->size2 + def->low2), 0);
    m->time1 = (f32)((long double)m->time1 + *dt);
    ResetNode(m->node1, m->nodeDef1);
    s = Swing(&m->time1, def->period1, &m->up1);
    Searchlight_TurnNode(m->nodeDef1, m->node1, (f32)(s * def->size1 + def->low1), 1);
    Frame_ToMatrix((HalMatrix*)((u8*)m->inst + 0x24), &m->frame, m->scale);
    if (!Spawn_IsNear(&m->frame.pos))
        Obj_Delete(obj->id);
}

static void Damage(GameObj* obj, SearchlightMem* m, const u8* hit)
{
    Searchlight_Sparks(obj, *(const u8* const*)(hit + 0x18));
    ActorOf(m->def)->value -= *(const u16*)(hit + 0xA);
    if (ActorOf(m->def)->value > 0)
        return;
    if (m->sounding) {
        m->sounding = 0;
        sndRemoveEmitter((SND_EMITTER*)m->emitter);
    }
    Model_ShowShadow(m->inst);
    ActorOf(m->def)->flags |= 0x2000;
    u32 owner = *(const u32*)(hit + 4);
    u8 byPlayer = 0;
    if (owner != 0xFFFF) {
        for (int i = 0; i < 2; i++) {
            if (owner == g_PlayerObjIds[i])
                byPlayer = 1;
        }
    }
    u32 n = (Random_Next() & 3) + 2;
    Searchlight_Explode(&ActorOf(m->def)->pos, m->inst, n, byPlayer);
    List_Remove(g_HitList, obj);
}

s32 __fastcall Searchlight_Handler(GameObj* obj, s32 msg, void* data)
{
    SearchlightMem* m = obj->mem;
    switch ((u16)msg) {
    case 6:
        Actor_LoadCraftModel((const char*)0x0052AA78);      // "sch_twr"
        return 1;
    case 1: {
        m->def = data;
        ModelInst* inst = Model_CreateInst((const char*)0x0052AA78, NULL);
        m->inst = inst;
        obj->inst = inst;
        obj->frame = &m->frame;
        inst->flags |= 8;
        if (ActorOf(m->def)->flags & 0x2000)
            Model_ShowShadow(m->inst);
        else
            List_Insert(g_HitList, obj);
        List_Insert(g_FadingList, obj);
        SearchlightDef* def = m->def;
        Shade_Sample((u8*)def, &ActorOf(def)->pos, 0xFFFF);
        Model_SetColor(m->inst, (const u8*)m->def + 0x44);
        m->sounding = 0;
        ModelInst* model = obj->inst;
        long double size = (long double)*(const f32*)&model->def->unk_3c * ActorOf(m->def)->scale.x;
        m->scale = (f32)size;
        m->radius = (f32)(size * model->def->drawScale);
        model->lodDist = (f32*)((u8*)m->def + 0x50);
        def = m->def;
        m->time1 = 0.0f;
        if (def->random1)
            m->time1 = (f32)((long double)Random_Float() * def->period1);
        m->up1 = 1;
        m->time2 = 0.0f;
        // Quirk: the random start of the second joint overwrites the first one's.
        if (def->random2)
            m->time1 = (f32)((long double)Random_Float() * m->def->period2);
        m->up2 = 1;
        ModelNode* nodeDef;
        m->node1 = Model_GetNode(obj->inst, (const char*)0x00533258, &nodeDef);    // "rot0"
        m->nodeDef1 = nodeDef;
        ResetNode(m->node1, nodeDef);
        m->node2 = Model_GetNode(obj->inst, (const char*)0x00533250, &nodeDef);    // "rot1"
        m->nodeDef2 = nodeDef;
        ResetNode(m->node2, nodeDef);
        ModelGlow_Alloc(m->inst);
        m->flicker = (f32)((long double)Random_Float() * 0.5f);
        m->length = 100.0f;
        m->brightness = 1.0f;
        const f32* rot = (const f32*)((const u8*)data + 0x1C);
        Frame_SetRotation(&m->frame, rot[0], rot[1], rot[2]);
        m->frame.pos = *(const HalVec3*)((const u8*)data + 0x10);
        m->velocity = (HalVec3){ 0.0f, 0.0f, 0.0f };
        Frame_ToMatrix((HalMatrix*)((u8*)m->inst + 0x24), &m->frame, m->scale);
        return 1;
    }
    case 2:
        ModelGlow_Free(m->inst);
        if (m->sounding)
            sndRemoveEmitter((SND_EMITTER*)m->emitter);
        Model_FreeInst(obj->inst);
        Spawn_AddToGrid((LevelActor*)m->def);
        return 1;
    case 3:
        Update(obj, m, data);
        return 1;
    case 4: {
        ModelView* views = data;
        if (Model_Draw(views, obj->inst, NULL, m->radius, 3) && !(ActorOf(m->def)->flags & 0x2000)) {
            Searchlight_Aim(m, *(const f32*)((const u8*)views + 0x290));
            ModelGlow_Draw(views, m->inst);
        }
        return 1;
    }
    case 5:
        Damage(obj, m, data);
        return 1;
    }
    return 0;
}
RE_HOOK(0x004EFBA0, Searchlight_Handler);
