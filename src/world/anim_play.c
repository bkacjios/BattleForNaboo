// Animations of models: loading and binding a file, sampling its curves at a time, posing an instance with them and
// the playback state that runs through the spans of the animation.
#include "re/hook.h"
#include "hal/hal.h"
#include "main/gameloop.h"
#include "main/model.h"
#include "gsys/gsys.h"

#include <stdio.h>
#include <string.h>

#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)

// Set by Anim_Pose for the curves it samples.
#define g_AnimStart         RE_GLOBAL(0x0054CE54, f32)
#define g_AnimEnd           RE_GLOBAL(0x0054CE58, f32)
#define g_AnimTime          RE_GLOBAL(0x0054CE5C, f32)
#define g_AnimRatio         RE_GLOBAL(0x0054CE60, f32)

void __fastcall Anim_Relocate(u8* block);

// A key of a curve of three values: up to the next key each value is a cubic of the time since this one, and at the
// time of the key it is value.
typedef struct AnimKey {
    f32 t;                      // +00
    f32 c[3][4];                // +04 for each value, highest power first
    f32 value[3];               // +34
} AnimKey;                      // 0x40

// The curves of one node.
typedef struct AnimTrack {
    u32      node;              // +00 of the skeleton
    char     name[8];           // +04 of the node
    u32      unk_0c;
    u32      numPos;            // +10
    AnimKey* P32 pos;               // +14
    u32      numRot;            // +18
    AnimKey* P32 rot;               // +1c radians
} AnimTrack;                    // 0x20

// What ModelDef.unk_40 points at.
typedef struct AnimData {
    ModelDef* P32  def;             // +00
    char       name[0x10];      // +04
    f32        scale[3];        // +14 of the positions
    f32        start;           // +20
    f32        end;             // +24
    u32        numTracks;       // +28
    AnimTrack* P32 tracks;          // +2c
    u32        numKeys;         // +30
    u16      (* P32 keys)[4];        // +34 frame, then 1 or 0xffff at the ends of a span, unk, whether it is a mark
} AnimData;

// A stretch of the animation that is played as one, with the frames in it that are told of.
typedef struct AnimSpan {
    u16 start, end;
    u16 numMarks;
    u16 marks[5];
} AnimSpan;                     // 0x10

enum {
    ANIM_PLAYING      = 0x1,
    ANIM_LOOP         = 0x2,
    ANIM_NEXT_LOOPS   = 0x4,
    ANIM_BLENDING     = 0x8,    // towards the next span
    ANIM_NEW_FRAME    = 0x10,
    ANIM_WRAPPED      = 0x10000,
    ANIM_ENDED        = 0x20000,
    ANIM_MARKED       = 0x40000
};

typedef struct AnimState {
    u32       flags;            // +00
    AnimSpan* P32 spans;            // +04
    u16       span, nextSpan;   // +08
    u16       mark, nextMark;   // +0c
    f32       time, nextTime;   // +10 frames
    f32       rate, nextRate;   // +18
    f32       blend;            // +20 of the way to the next span
    f32       blendRate;        // +24
    u32       frame;            // +28 the times in 1/64, the next one in the high half
    u32       unk_2c;
} AnimState;

// The last key at or before the time, by bisection.
AnimKey* __fastcall Anim_KeyAt(AnimKey* keys, u32 count, f32 time)
{
    long double lo = 0.0f;
    f32 hi = hal_Rounded((long double)(u32)(count - 1));
    if ((long double)(u32)(count - 1) - lo > 1.0f) {
        do {
            long double mid = ((long double)hi - lo) * 0.5f + lo;
            s32 i = (s32)(s64)mid;
            f32 whole = hal_Rounded((long double)i);
            if ((mid < whole || mid > whole) && !(mid > 0.0f))
                i--;
            AnimKey* key = &keys[i];
            if (!(key->t > time)) {
                if ((u32)i == count - 1 || keys[i + 1].t > time)
                    return key;
            }
            if (key->t >= time)
                hi = hal_Rounded((long double)(u32)i);
            else
                lo = (long double)(u32)i;
        } while ((long double)hi - lo > 1.0f);
    }
    s32 k = (s32)(s64)lo;
    time = hal_Rounded(0.0f + (long double)time);
    if (!(keys[k].t > time))
        return &keys[k];
    if (lo < hi || lo > hi) {
        k = (s32)(s64)hi;
        if (!(keys[k].t > time))
            return &keys[k];
    }
    return 0;
}
RE_HOOK(0x004A3410, Anim_KeyAt);

// The three values of a curve at g_AnimTime, from the key found for the time.
static inline void Anim_Cubic(const AnimKey* key, f32 saved, HalVec3* out)
{
    long double since = (long double)saved - key->t;
    f32 d = hal_Rounded(since);
    f32* v = &out->x;
    if (!(since < 0.0f || since > 0.0f)) {
        for (u32 i = 0; i < 3; i++)
            v[i] = key->c[i][3];
        return;
    }
    for (u32 i = 0; i < 3; i++) {
        const f32* c = key->c[i];
        if (!(c[0] < 0.0f || c[0] > 0.0f) && !(c[1] < 0.0f || c[1] > 0.0f) && !(c[2] < 0.0f || c[2] > 0.0f))
            v[i] = c[3];
        else
            v[i] = hal_Rounded((((long double)d * c[0] + c[1]) * d + c[2]) * d + c[3]);
    }
}

// Position and rotation of a track at the time: 1 and 2 for those it has. The time is kept inside the curve to find
// the key, but the cubic is taken at g_AnimTime.
u32 __fastcall Anim_Sample(const AnimTrack* track, HalVec3* pos, f32 time, HalVec3* rot)
{
    f32 saved = g_AnimTime;
    u32 has = 0;
    if (track->numPos > 0) {
        const AnimKey* keys = track->pos;
        if (!(time >= keys[0].t))
            time = keys[0].t;
        else if (time > keys[(s32)(track->numPos - 1)].t)
            time = keys[(s32)(track->numPos - 1)].t;
        const AnimKey* key = Anim_KeyAt(track->pos, track->numPos, time);
        if (__builtin_fabsl((long double)time - key->t) > 0.0f ||
            __builtin_isnan((long double)time - key->t))
            Anim_Cubic(key, saved, pos);
        else
            *pos = (HalVec3){ key->value[0], key->value[1], key->value[2] };
        has = 1;
    }
    if (track->numRot > 0) {
        const AnimKey* keys = track->rot;
        if (!(time >= keys[0].t))
            time = keys[0].t;
        else if (time > keys[(s32)(track->numRot - 1)].t)
            time = keys[(s32)(track->numRot - 1)].t;
        const AnimKey* key = Anim_KeyAt(track->rot, track->numRot, time);
        if (__builtin_fabsl((long double)time - key->t) > 0.0f ||
            __builtin_isnan((long double)time - key->t))
            Anim_Cubic(key, saved, rot);
        else
            *rot = (HalVec3){ key->value[0], key->value[1], key->value[2] };
        has |= 2;
    }
    return has;
}
RE_HOOK(0x004A3870, Anim_Sample);

// Sets the node matrices of an instance to the animation at a time.
// Quirk: nothing is done unless blend is 0, so there is no pose while one span blends into the next; next is unused.
void __thiscall Anim_Pose(ModelInst* inst, f32 time, f32 next, f32 blend)
{
    (void)next;
    const AnimData* anim = inst->def->unk_40;
    if (!anim || blend < 0.0f || blend > 0.0f)
        return;
    g_AnimStart = anim->start;
    if (!(g_AnimStart < 0.0f || g_AnimStart > 0.0f))
        g_AnimStart = 1.0f;
    g_AnimEnd = anim->end;
    long double length = (long double)g_AnimEnd - g_AnimStart;
    f32 ratio = hal_Rounded(((long double)time - g_AnimStart) / length);
    f32 mapped = hal_Rounded(length * ratio + g_AnimStart);

    u32 has = 0;
    for (u32 i = 0; i < anim->numTracks; i++) {
        const AnimTrack* track = &anim->tracks[i];
        HalVec3 pos = { 0.0f, 0.0f, 0.0f };
        HalVec3 rot = { 0.0f, 0.0f, 0.0f };
        if (blend < 1.0f || blend > 1.0f) {
            g_AnimRatio = ratio;
            g_AnimTime = mapped;
            has = Anim_Sample(track, &pos, time, &rot);
        }
        pos.x = hal_Rounded((long double)pos.x * anim->scale[0]);
        pos.y = hal_Rounded(-((long double)pos.y * anim->scale[1]));
        pos.z = hal_Rounded(-((long double)pos.z * anim->scale[2]));

        u32 n = track->node;
        const ModelNode* part = inst->def->skeleton->nodes[n].node;
        HalMatrix m, turn;
        hal_MtxIdentity(&m);
        if (part->flags & 1)
            hal_MtxAddTranslation(&m, -part->pivot.x, -part->pivot.y, -part->pivot.z);
        if (part->flags & 2)
            hal_MtxPreScale(&m, part->scale.x, part->scale.y, part->scale.z);

        hal_MtxIdentity(&turn);
        if (has & 2) {
            if (rot.x < 0.0f || rot.x > 0.0f)
                hal_MtxRotateX(&turn, hal_Rounded((long double)rot.x * 57.29578f));
            if (rot.y < 0.0f || rot.y > 0.0f)
                hal_MtxRotateY(&turn, hal_Rounded(-((long double)rot.y * 57.29578f)));
            if (rot.z < 0.0f || rot.z > 0.0f)
                hal_MtxRotateZ(&turn, hal_Rounded(-((long double)rot.z * 57.29578f)));
        } else if (part->flags & 4) {
            hal_MtxMulQuat(&turn, &part->rot);
        } else {
            HalMatrix rest = part->draw.local;
            rest.t = (HalVec3){ 0.0f, 0.0f, 0.0f };
            hal_MtxMul(&rest, &turn, &turn);
        }
        hal_MtxMul(&turn, &m, &m);

        if (part->flags & 1)
            hal_MtxAddTranslation(&m, part->pivot.x, part->pivot.y, part->pivot.z);
        if (has & 1) {
            m.t.x = hal_Rounded((long double)m.t.x + pos.x);
            m.t.y = hal_Rounded((long double)m.t.y + pos.y);
            m.t.z = hal_Rounded((long double)m.t.z + pos.z);
        } else if (part->flags & 8) {
            hal_MtxAddTranslation(&m, part->offset.x, part->offset.y, part->offset.z);
        }
        inst->nodes[n].draw.local = m;
    }
}
RE_HOOK(0x004A3D70, Anim_Pose);

// Makes a loaded file ready for its model: pointers, the model's name and the nodes of the tracks by name.
void __fastcall Anim_Bind(ModelDef* def)
{
    AnimData* anim = def->unk_40;
    Anim_Relocate((u8*)anim);
    anim->def = def;
    strncpy(anim->name, def->name, 0x10);
    for (u32 i = 0; i < anim->numTracks; i++) {
        AnimTrack* track = &anim->tracks[i];
        track->node = 0;
        u32 numNodes = def->skeleton->numNodes;
        for (u32 n = 0; n < numNodes; n++) {
            const char* name = def->nodeNames[n].name;
            u32 k = 0;
            while (k < 8 && track->name[k] && track->name[k] == name[k])
                k++;
            if (track->name[k] == name[k] || k == 8) {
                track->node = def->nodeNames[n].node;
                break;
            }
        }
    }
}
RE_HOOK(0x004A36A0, Anim_Bind);

// Loads NAME_ANM of the level and relocates it. Quirk: the block is then forgotten; returns 0.
u32 __fastcall Anim_Load(const char* model)
{
    char name[0x50];
    sprintf(name, "%s_ANM", model);
    u32 length = gsys_GetResourceLength(g_LevelResGroup, name);
    u8* block = gsys_malloc(length, 0);
    s32 slot = gsys_LoadResource(g_GameThreadId, 0, g_LevelResGroup, name, 0);
    gsys_GetData(g_GameThreadId, 0, slot, 0, length, block);
    gsys_UnloadResource(g_GameThreadId, slot);
    Anim_Relocate(block);
    return 0;
}
RE_HOOK(0x004A37B0, Anim_Load);

// The spans of a model's animation, at most max, from the keys that start and end them.
void __fastcall Anim_ReadSpans(const char* model, AnimSpan* spans, u32 max)
{
    spans[0].start = 0xffff;
    const ModelDef* def = Model_Find(model);
    if (!def)
        return;
    const AnimData* anim = def->unk_40;
    if (!anim)
        return;
    u32 span = 0;
    spans[0].numMarks = 0;
    for (u32 i = 0; i < anim->numKeys; i++) {
        const u16* key = anim->keys[i];
        if (key[1] == 1)
            spans[span].start = key[0];
        if (key[3] != 0 && spans[span].numMarks < 5) {
            ((u16*)spans)[span * 8 + spans[span].numMarks + 3] = key[0];
            spans[span].numMarks++;
        }
        if (key[1] == 0xffff) {
            spans[span].end = key[0];
            if (++span >= max)
                return;
            spans[span].numMarks = 0;
            spans[span].start = 0xffff;
        }
    }
}
RE_HOOK(0x004A44F0, Anim_ReadSpans);

// A frame on: the blend towards the next span, then both spans by their rates.
void __thiscall Anim_Advance(AnimState* s, f32 dt)
{
    u32 flags = s->flags;
    if (!flags)
        return;
    flags &= 0xffff;
    s->flags = flags;
    if (flags & ANIM_BLENDING) {
        long double blend = (long double)dt * s->blendRate + s->blend;
        s->blend = hal_Rounded(blend);
        if (!(blend < 1.0f) && !__builtin_isnan(blend)) {
            s->span = s->nextSpan;
            s->time = s->nextTime;
            s->mark = s->nextMark;
            s->rate = s->nextRate;
            s->flags = ((flags >> 1) & ANIM_LOOP) | (flags & 0xfffffff5);
        }
    }

    u32 frame = 0;
    for (u32 i = 0; i < 2; i++) {
        f32* time = &(&s->time)[i];
        u16* mark = &(&s->mark)[i];
        f32 t = hal_Rounded((long double)dt * (&s->rate)[i] + *time);
        const AnimSpan* span = &s->spans[(&s->span)[i]];
        *time = t;
        u16 end = span->end;
        if ((u16)(s64)t >= end) {
            if (s->flags & (2u << i)) {
                *time = hal_Rounded(((long double)t - (s32)end) + (s32)span->start);
                *mark = 0;
                s->flags |= ANIM_WRAPPED;
            } else {
                *time = hal_Rounded((long double)(s32)end);
                s->flags |= ANIM_ENDED;
            }
        }
        if (span->numMarks > *mark) {
            s32 at = span->marks[*mark];
            if ((s32)(s64)*time >= at) {
                s->flags |= ANIM_MARKED;
                (*mark)++;
                s->unk_2c = 0;
            }
        }
        frame = (u32)(s64)((long double)*time * 64.0f) | (frame << 16);
        if (!(s->flags & ANIM_BLENDING))
            break;
    }
    if (s->frame != frame) {
        s->frame = frame;
        s->flags |= ANIM_NEW_FRAME;
    }
}
RE_HOOK(0x004A45D0, Anim_Advance);

// Poses the instance if the state has come to another frame.
void __fastcall Anim_Apply(AnimState* s, ModelInst* inst)
{
    if (!inst->def->unk_40 || !(s->flags & ANIM_NEW_FRAME))
        return;
    s->flags &= ~(u32)ANIM_NEW_FRAME;
    if (s->flags & ANIM_BLENDING)
        Anim_Pose(inst, s->time, s->nextTime, s->blend);
    else
        Anim_Pose(inst, s->time, 0.0f, 0.0f);
}
RE_HOOK(0x004A4800, Anim_Apply);

// Plays a span from offset frames into it: at once, or blended in over blendTime from the one playing.
void __fastcall Anim_Play(AnimState* s, u32 span, u8 loop, f32 rate, f32 offset, f32 blendTime)
{
    u32 flags = s->flags;
    if ((flags & ANIM_PLAYING) && (blendTime < 0.0f || blendTime > 0.0f)) {
        long double step = 1.0f / (long double)blendTime;
        s->nextSpan = (u16)span;
        s->flags = ((loop ? ANIM_NEXT_LOOPS : 0) + ANIM_BLENDING) | (flags & ~(u32)ANIM_NEXT_LOOPS);
        s->blend = 0.0f;
        s->nextMark = 0;
        s->blendRate = hal_Rounded(step);
        u16 start = s->spans[span].start;
        s->nextRate = rate;
        s->nextTime = hal_Rounded((long double)(s32)start + offset);
    } else {
        s->span = (u16)span;
        s->mark = 0;
        s->flags = ((loop ? ANIM_LOOP : 0) + ANIM_PLAYING) | (flags & 0xfffffff1);
        u16 start = s->spans[span].start;
        s->rate = rate;
        s->time = hal_Rounded((long double)(s32)start + offset);
    }
}
RE_HOOK(0x004A4870, Anim_Play);
