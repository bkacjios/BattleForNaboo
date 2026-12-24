// Four sets of up to 16 meshes that share a material whose texture scrolls and whose alpha pulses.
#include "re/hook.h"
#include "main/fx_scroll.h"

#include <math.h>
#include <string.h>

RE_VAR(0x00559960, FxScrollSet[4], g_ScrollSets);
RE_VAR_DEF(0x00559960, 0x1c0, FxScrollSet[4], g_ScrollSets);
#define g_halMaterials   RE_ARRAY(0x00604D00, HalMaterial)
RE_VAR(0x005448EC, TexRecord*, g_Unk_5448ec);
RE_VAR_DEF(0x005448EC, 4, TexRecord*, g_Unk_5448ec);

// The alpha of the objects' colours.
static void SetObjectsByte17(HalObject* objects, u8 value)
{
    for (HalObject* o = objects; o != NULL; o = o->next)
        ((u8*)&o->unk_14)[3] = value;
}

// The objects of the instance and those of its model.
static void SetItemByte17(ModelInst* item, u8 value)
{
    SetObjectsByte17(item->nodes[0].node.data->objects->source, value);
    FxScroll_SetNodesByte17(&item->nodes[0].node, value, 1);
}

// The phases of the first set, as bits.
void __fastcall FxScroll_GetOffset(u32* a, u32* b)
{
    memcpy(a, &g_ScrollSets[0].phaseU, 4);
    memcpy(b, &g_ScrollSets[0].phaseV, 4);
}
RE_HOOK(0x004DEDD0, FxScroll_GetOffset);

// Sets the alpha of the last set's meshes.
void __fastcall FxScroll_SetAlpha(u8 alpha)
{
    for (int i = 0; i < 16; i++) {
        ModelInst* item = g_ScrollSets[3].items[i];
        if (item != NULL)
            SetItemByte17(item, alpha);
    }
}
RE_HOOK(0x004DEDF0, FxScroll_SetAlpha);

void __fastcall FxScroll_SetNodesByte17(HalNode* node, u8 value, u8 all)
{
    while (node != NULL) {
        SetObjectsByte17(node->data->objects, value);
        node = node->children;
        if (all == 0)
            break;
    }
}
RE_HOOK(0x004DEE40, FxScroll_SetNodesByte17);

void __cdecl FxScroll_Reset(void)
{
    memset(g_ScrollSets, 0, sizeof(g_ScrollSets));
}
RE_HOOK(0x004DEE80, FxScroll_Reset);

void __cdecl FxScroll_Shutdown(void)
{
    memset(g_ScrollSets, 0, sizeof(g_ScrollSets));
}
RE_HOOK(0x004DEEB0, FxScroll_Shutdown);

// Creates the material of set 1-4 and resets the set's animation. 0xffff for another number.
u16 __fastcall FxScroll_CreateMaterial(const HalMaterial* desc, HalTexInfo* tex, u16 set)
{
    static void(__fastcall* const init[4])(FxScrollSet*) = {
        FxScroll_InitSet1, FxScroll_InitSet2, FxScroll_InitSet3, FxScroll_InitSet4,
    };
    u32 i = set - 1u;
    if (i > 3)
        return 0xFFFF;
    tex->flags |= HALTEXF_SINGLELEVEL;
    tex->mip[1] = tex->mip[0];
    u16 material = hal_MaterialCreateAuto(desc, tex, 0);
    g_ScrollSets[i].material = material;
    init[i](&g_ScrollSets[i]);
    return material;
}
RE_HOOK(0x004DEEE0, FxScroll_CreateMaterial);

void __fastcall FxScroll_InitSet1(FxScrollSet* set)
{
    set->speedU = 0.1f;
    set->v = 0;
    set->u = 0;
    set->speedV = 0.2f;
    set->speedAlpha = 0.5f;
    set->unk_6c = 0x80;
    set->alpha = 0xFF;
}
RE_HOOK(0x004DF020, FxScroll_InitSet1);

void __fastcall FxScroll_InitSet2(FxScrollSet* set)
{
    set->speedU = 0.4f;
    set->v = 0;
    set->u = 0;
    set->speedV = 0.2f;
    set->speedAlpha = 1.0f;
    set->alpha = 0xFF;
}
RE_HOOK(0x004DF060, FxScroll_InitSet2);

void __fastcall FxScroll_InitSet3(FxScrollSet* set)
{
    set->speedU = 0.1f;
    set->v = 0;
    set->u = 0;
    set->speedV = 0.04f;
    set->unk_60 = 1.0f;
    set->unk_6c = 0x80;
}
RE_HOOK(0x004DF0A0, FxScroll_InitSet3);

void __fastcall FxScroll_InitSet4(FxScrollSet* set)
{
    set->speedU = 0.1f;
    set->v = 0;
    set->u = 0;
    set->speedV = 0.04f;
    set->unk_60 = 1.0f;
    set->unk_6c = 0x80;
}
RE_HOOK(0x004DF0E0, FxScroll_InitSet4);

// The model code calls these two through its own declarations.
void __fastcall FxScroll_AddDef(void* def, u32 set);
void __fastcall FxScroll_AddInst(void* def, ModelInst* inst, u16 set);

// Empty in the released game.
void __fastcall FxScroll_AddDef(void* def, u32 set)
{
    (void)def;
    (void)set;
}
RE_HOOK(0x004DF120, FxScroll_AddDef);

// Adds a new model instance to set 1-4 and gives its meshes the flags and alpha of the set.
void __fastcall FxScroll_AddInst(void* def, ModelInst* inst, u16 set)
{
    (void)def;
    u32 i = set - 1u;
    if (i > 3)
        return;
    FxScroll_AddItem(&g_ScrollSets[i], inst);
    HalObject* list = inst->nodes[0].node.data->objects->source;
    if (list != NULL)
        FxScroll_SetListFlags(list, 0x9000000, 0xFC00000, 0x400, 0);
    FxScroll_SetNodesFlags(&inst->nodes[0].node, 0, 0, 0x400, 0);
    FxScroll_SetNodesByte1C(&inst->nodes[0].node, i == 1 ? 0xC0 : 0x80, 1);
    if (i == 3)
        FxScroll_SetAlpha(0x80);
}
RE_HOOK(0x004DF140, FxScroll_AddInst);

void __fastcall FxScroll_SetNodesByte1C(HalNode* node, u8 value, u8 all)
{
    while (node != NULL) {
        for (HalObject* o = node->data->objects; o != NULL; o = o->next)
            *(u8*)&o->unk_1c = value;
        node = node->children;
        if (all == 0)
            break;
    }
}
RE_HOOK(0x004DF2F0, FxScroll_SetNodesByte1C);

// Changes the flags and the render flags of every object of a list.
void __fastcall FxScroll_SetListFlags(HalObject* list, u32 set1, u32 clear1, u32 set2, u32 clear2)
{
    for (; list != NULL; list = list->next) {
        list->flags = (list->flags & ~clear1) | set1;
        list->renderFlags = (list->renderFlags & ~clear2) | set2;
    }
}
RE_HOOK(0x004DF330, FxScroll_SetListFlags);

void __fastcall FxScroll_SetNodesFlags(HalNode* node, u32 set1, u32 clear1, u32 set2, u32 clear2)
{
    for (; node != NULL; node = node->children) {
        HalObject* list = node->data->objects;
        if (list != NULL)
            FxScroll_SetListFlags(list, set1, clear1, set2, clear2);
    }
}
RE_HOOK(0x004DF380, FxScroll_SetNodesFlags);

void __fastcall FxScroll_AddItem(FxScrollSet* set, ModelInst* item)
{
    if (set->count >= 16)
        return;
    for (int i = 0; i < 16; i++) {
        if (set->items[i] == NULL) {
            set->items[i] = item;
            set->count++;
            return;
        }
    }
}
RE_HOOK(0x004DF3D0, FxScroll_AddItem);

void __fastcall FxScroll_RemoveFromSet(void* def, ModelInst* item, u16 set)
{
    (void)def;
    FxScroll_RemoveItem(&g_ScrollSets[set - 1], item);      // 1-4, as FxScroll_AddInst
}
RE_HOOK(0x004DF410, FxScroll_RemoveFromSet);

void __fastcall FxScroll_RemoveItem(FxScrollSet* set, ModelInst* item)
{
    if (set->count == 0)
        return;
    for (int i = 0; i < 16; i++) {
        if (set->items[i] == item) {
            set->items[i] = NULL;
            set->count--;
            return;
        }
    }
}
RE_HOOK(0x004DF450, FxScroll_RemoveItem);

void __stdcall FxScroll_Update(f32 dt)
{
    for (int i = 0; i < 4; i++) {
        FxScrollSet* set = &g_ScrollSets[i];
        if (set->material == 0 || set->count == 0)
            continue;
        u16 slot = g_halMaterials[set->material].texture;
        if (g_Unk_5448ec[slot].unk_0c == 0)
            continue;
        switch (i) {
        case 0: FxScroll_UpdateSet1(set, dt); break;
        case 1: FxScroll_UpdateSet2(set, dt); break;
        case 2: FxScroll_UpdateSet3(set, dt); break;
        case 3: FxScroll_UpdateSet4(set, dt); break;
        }
    }
}
RE_HOOK(0x004DF490, FxScroll_Update);

static double Fsin(double x)
{
    __asm__("fsin" : "=t"(x) : "0"(x));
    return x;
}

// phase += dt * speed, wrapped at 1. With `atOne` a sum of exactly 1 wraps too. Not inlined, and the sum goes through
// memory: the original rounds it to f32 before the fmod and before the phase is used.
__attribute__((noinline)) static void Advance(f32* phase, f32 speed, f32 dt, bool atOne)
{
    double sum = (double)dt * speed + *phase;
    volatile f32 stored = (f32)sum;
    *phase = stored;
    if (atOne ? !(sum < 1.0) : sum > 1.0)
        *(volatile f32*)phase = (f32)fmod(stored, 1.0);
}

static void SetSetAlpha(FxScrollSet* set, u8 alpha)
{
    if (alpha == set->alpha)
        return;
    set->alpha = alpha;
    for (int i = 0; i < 16; i++) {
        if (set->items[i] != NULL)
            SetItemByte17(set->items[i], alpha);
    }
}

void __thiscall FxScroll_UpdateSet1(FxScrollSet* set, f32 dt)
{
    Advance(&set->phaseU, set->speedU, dt, true);
    set->u = (s32)(set->phaseU * 1024.0f);
    Advance(&set->phaseV, set->speedV, dt, false);
    set->v = (s32)(Fsin(set->phaseV * 6.2831854820251465) * 80.0f);
    Advance(&set->phaseAlpha, set->speedAlpha, dt, true);
    SetSetAlpha(set, (u8)(200 - (u8)(s32)(Fsin(set->phaseAlpha * 3.1415927410125732) * 30.0f)));
}
RE_HOOK(0x004DF570, FxScroll_UpdateSet1);

void __thiscall FxScroll_UpdateSet2(FxScrollSet* set, f32 dt)
{
    Advance(&set->phaseV, set->speedV, dt, false);
    set->v = (s32)(Fsin(set->phaseV * 6.2831854820251465) * 80.0f);
    Advance(&set->phaseU, set->speedU, dt, true);
    set->u = (s32)(set->phaseU * 1024.0f);
    Advance(&set->phaseAlpha, set->speedAlpha, dt, true);
    SetSetAlpha(set, (u8)(0xFF - (u8)(s32)(Fsin(set->phaseAlpha * 3.1415927410125732) * 60.0f)));
}
RE_HOOK(0x004DF6E0, FxScroll_UpdateSet2);

void __thiscall FxScroll_UpdateSet3(FxScrollSet* set, f32 dt)
{
    Advance(&set->phaseV, set->speedV, dt, true);
    set->v = (s32)(set->phaseV * 1024.0f);
}
RE_HOOK(0x004DF850, FxScroll_UpdateSet3);

void __thiscall FxScroll_UpdateSet4(FxScrollSet* set, f32 dt)
{
    Advance(&set->phaseV, set->speedV, dt, true);
    set->v = (s32)(set->phaseV * 1024.0f);
}
RE_HOOK(0x004DF8C0, FxScroll_UpdateSet4);

RE_FUNC(0x00505601, void*, __cdecl, crt_new, (u32 size));

// Before WinMain: the constructor of the original's global.
void __cdecl FxScroll_StaticInit(void)
{
    g_Unk_5448ec = crt_new(0x800 * sizeof(TexRecord));
}
RE_HOOK(0x00439A70, FxScroll_StaticInit);
