#include "main/gameloop.h"
#include "main/glows.h"
#include "main/light_set.h"
#include "main/object.h"
#include "re/hook.h"

#include <string.h>

// A cached locator frame.
typedef struct ObjFrameSlot {
    ObjFrame frame;
    u8 unk_24[0xc];
} ObjFrameSlot;             // 0x30

#define g_GlowSlots       RE_ARRAY(0x00558130, GlowSlot)      // [0x40]; an instance holds one more than the index
#define g_GlowSets        RE_ARRAY(0x00558370, GlowSet)       // [0x20]
RE_VAR(0x00558594, void*, g_GlowFrames);
#define g_GlowFrameSlots RE_VIEW(ObjFrameSlot*, g_GlowFrames)   // [0x80]
#define g_GlowStamp       RE_GLOBAL(0x00559318, u32)          // frame of the last drawn glow
#define g_GlowFrameFreeCount RE_GLOBAL(0x0055931C, u16)
RE_VAR(0x00559320, u16*, g_GlowFrameFree);
RE_VAR_DEF(0x00559320, 4, u16*, g_GlowFrameFree);
#define g_GlowSetCount    RE_GLOBAL(0x00559328, u32)
#define g_GlowSlotFree    RE_ARRAY(0x0055932C, u8)
#define g_GlowSlotFreeCount RE_GLOBAL(0x00558810, u8)
RE_VAR(0x00558818, HalSprite [0x40], g_GlowSprites);
RE_VAR_DEF(0x00558818, 0xb00, HalSprite [0x40], g_GlowSprites);
#define g_GlowSpriteCount RE_GLOBAL(0x005587A8, u32)
RE_VAR(0x0055880C, const ObjFrame*, g_GlowCamera);
RE_VAR_DEF(0x0055880C, 4, const ObjFrame*, g_GlowCamera);
#define g_GlowPulses      RE_ARRAY(0x005328F8, GlowPulse)     // [6]
#define g_GlowTypes       RE_ARRAY(0x00532570, GlowType)
RE_VAR(0x00559B84, u16*, g_ParticleTex);
#define g_FrameCount      RE_GLOBAL(0x00542D28, u32)
#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)

RE_FUNC(0x0044C840, const ObjFrame*, __fastcall, Camera_Frame, (u32 camera));

// Gives an instance of a model with glows a slot. Returns 0 if the model has none or no slot is left.
u8 __fastcall ModelGlow_Alloc(ModelInst* inst)
{
    ModelDef* def = inst->def;
    if (def->glowSet == 0xFFFF || g_GlowSlotFreeCount == 0)
        return 0;
    if (def->glowSet == 0) { // the model's set has not been looked for
        ModelLocatorIter it;
        s32 n = 0;
        GlowSet* set = NULL;
        if ((s32)g_GlowSetCount < 0x20 && Model_FirstLocator(inst, &it)) {
            set = &g_GlowSets[g_GlowSetCount];
            s32 group = 0;
            do {
                if (it.name[0] == 'g' && it.name[1] == 'l' && it.name[2] == 'w') {
                    u32 type = 0;
                    while (g_GlowTypes[type].letter != 0 && g_GlowTypes[type].letter != it.name[3])
                        type++;
                    set->locator[n] = (u8)group;
                    set->type[n] = (u8)type;
                    group++;
                    if (++n >= 8)
                        break;
                } else {
                    group++;
                }
            } while (Model_NextLocator(&it));
        }
        if (n == 0) {
            def->glowSet = 0xFFFF;
            return 0;
        }
        set->count = (u8)n;
        g_GlowSetCount++;
        def->glowSet = (u16)g_GlowSetCount;
    }
    u8 free = (u8)(g_GlowSlotFreeCount - 1);
    g_GlowSlotFreeCount = free;
    GlowSlot* slot = &g_GlowSlots[g_GlowSlotFree[free]];
    slot->set = (u8)(def->glowSet - 1);
    memset(slot->frame, 0, sizeof(slot->frame));
    inst->glowSlot = (u8)(g_GlowSlotFree[free] + 1);
    return 1;
}
RE_HOOK(0x004D5090, ModelGlow_Alloc);

// Gives back an instance's slot and cached frames.
void __fastcall ModelGlow_Free(ModelInst* inst)
{
    u8 id = inst->glowSlot;
    if (id == 0)
        return;
    const GlowSlot* slot = &g_GlowSlots[id - 1];
    for (s32 i = g_GlowSets[slot->set].count - 1; i >= 0; i--) {
        if (slot->frame[i] != 0)
            g_GlowFrameFree[g_GlowFrameFreeCount++] = (u16)(slot->frame[i] - 1);
    }
    g_GlowSlotFree[g_GlowSlotFreeCount] = (u8)(inst->glowSlot - 1);
    g_GlowSlotFreeCount++;
    inst->glowSlot = 0;
}
RE_HOOK(0x004D5250, ModelGlow_Free);

static void UpdatePulses(f32 dt)
{
    for (s32 i = 0; i < 6; i++) {
        GlowPulse* p = &g_GlowPulses[i];
        long double phase = (long double)p->speed * dt + p->phase;
        p->phase = hal_Rounded(phase);
        if (!(phase < 2.0f))
            p->phase = 0.0f;
        long double up = p->phase > 1.0f ? 2.0f - (long double)p->phase : (long double)p->phase;
        long double past = up - p->offset;
        f32 stored = hal_Rounded(past);
        if (past > 0.0f)
            p->value = stored > p->width ? 1.0f : (f32)((long double)stored / p->width);
        else
            p->value = 0.0f;
    }
}

// Adds the sprites of an instance's glows to the first view.
void __fastcall ModelGlow_Draw(ModelView* views, ModelInst* inst)
{
    // Quirk: an instance without a slot uses the record before the first.
    GlowSlot* slot = (GlowSlot*)(uintptr_t)RE_ADDR(0x00558127) + inst->glowSlot;

    if (g_GlowStamp != g_FrameCount) {
        g_GlowStamp = g_FrameCount;
        g_GlowSpriteCount = 0;
        g_GlowCamera = Camera_Frame(0);
        UpdatePulses(((const DrawMsg*)views)->dt);
    }
    if (inst->flags & INSTF_SHADOW) {
        ModelGlow_Free(inst);
        return;
    }
#ifdef RE_FIXES
    if (inst->glowSlot == 0)
        return;
#endif

    const GlowSet* set = &g_GlowSets[slot->set];
    u32 count = g_GlowSpriteCount;
    if ((s32)count >= 0x40)
        return;
    HalSprite* sprite = &g_GlowSprites[count];

    for (s32 i = set->count - 1; i >= 0; i--) {
        s32 group = set->locator[i];
        const GlowType* type = &g_GlowTypes[set->type[i]];
        const ObjFrame* frame;
        ObjFrame temp;
        u8 cached = slot->frame[i];
        if (cached != 0) {
            frame = &g_GlowFrameSlots[cached - 1].frame;
        } else if ((inst->flags & INSTF_KEEPSPHERE) && g_GlowFrameFreeCount > 0) { // a still instance keeps its frames
            u16 index = g_GlowFrameFree[--g_GlowFrameFreeCount];
            u8 one = (u8)(index + 1);
            slot->frame[i] = one;
            ObjFrame* keep = &g_GlowFrameSlots[one - 1].frame;
            Model_GetLocatorFrameEx(inst, NULL, 0, &group, keep, NULL, 0);
            frame = keep;
        } else {
            Model_GetLocatorFrameEx(inst, NULL, 0, &group, &temp, NULL, 0);
            frame = &temp;
        }

        const ObjFrame* camera = g_GlowCamera;
        HalVec3 to;
        to.x = (f32)((long double)frame->pos.x - camera->pos.x);
        to.y = (f32)((long double)frame->pos.y - camera->pos.y);
        to.z = (f32)((long double)frame->pos.z - camera->pos.z);
        long double dist = ((long double)hal_VecNormalize(&to) - type->near) * 64.0f;
        f32 size = (f32)((long double)type->size * 0.03125f);
        dist = dist * 0.25f;
        f32 reach = hal_Rounded(dist);
        if (dist > 32000.0f)
            continue;

        long double facing = type->facing - ((long double)to.z * frame->fwd.z + (long double)to.y * frame->fwd.y
                                             + (long double)to.x * frame->fwd.x);
        if (facing < 0.0f)
            facing = 0.0f;
        else if (facing > 1.0f)
            facing = 1.0f;
        u8 alpha = (u8)(s32)((long double)inst->alpha * facing * 0.003921569f * g_GlowPulses[type->pulse].value
                             * type->rgba[3]);
        ((u8*)&sprite->rgba)[3] = alpha;
        if (alpha < 4)
            continue;

        sprite->flags = HALSPR_TRANS | HALSPR_OWNCOLOUR;
        sprite->pivotY = 0;
        sprite->pivotX = 0;
        sprite->height = size;
        sprite->width = size;
        u8* rgb = (u8*)&sprite->rgba;
        rgb[0] = type->rgba[0];
        rgb[1] = type->rgba[1];
        rgb[2] = type->rgba[2];
        sprite->material = g_ParticleTex[0x24 / 2];
        sprite->pos[0] = (s16)(s32)((long double)reach * to.x);
        sprite->pos[1] = (s16)(s32)((long double)reach * to.y);
        sprite->pos[2] = (s16)(s32)((long double)reach * to.z);
        camera = g_GlowCamera;
        long double turn = (long double)to.z * camera->fwd.z + (long double)to.y * camera->fwd.y + (long double)to.x * camera->fwd.x;
        turn -= 0.5f;
        sprite->angle = (f32)((turn + turn) * 180.0f);
        if (set->type[i] == 0x1A) {
            if (g_LevelHasRooms)
                LightSet_AddSteady(&frame->pos, (const u32*)rgb, 40.0f, 0xFFFF, LIGHTE_ONCE, 1.0f);
            else
                LightSet_AddSteady(&frame->pos, (const u32*)rgb, 10.0f, 0xFFFF, LIGHTE_ONCE, 0.7f);
        }

        sprite->next = views[0].farObject.prims;
        views[0].farObject.prims = sprite;
        sprite++;
        g_GlowSpriteCount = ++count;
        if (count >= 0x40)
            break;
    }
}
RE_HOOK(0x004D5310, ModelGlow_Draw);
