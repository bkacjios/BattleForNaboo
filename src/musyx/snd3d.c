// MusyX 3D sound: rooms (each with its own studio), emitters and listeners, and the vector maths they
// use. s3dHandle runs once per frame: it works out volume, pan, surround and doppler per emitter and
// starts, pauses or stops its voice. Emitters with the same group id compete for voices.
#include "musyx/lib.h"

RE_VAR(0x00628B24, SND_EMITTER*, g_s3dEmitterRoot);
RE_VAR_DEF(0x00628B24, 4, SND_EMITTER*, g_s3dEmitterRoot);
RE_VAR(0x00628B14, SND_LISTENER*, g_s3dListenerRoot);
RE_VAR_DEF(0x00628B14, 4, SND_LISTENER*, g_s3dListenerRoot);
RE_VAR(0x00628B28, SND_ROOM*, g_s3dRoomRoot);
RE_VAR_DEF(0x00628B28, 4, SND_ROOM*, g_s3dRoomRoot);
#define g_s3dRoomMask      RE_GLOBAL(0x0055FFB8, u32)               // rooms that have a studio
#define g_s3dStudioBase    RE_GLOBAL(0x00560340, u8)                // first studio of the rooms
#define g_s3dNumStudios    RE_GLOBAL(0x00560342, u8)
RE_VAR(0x0055FC68, S3D_EMITTER_GROUP [32], g_s3dGroups);
RE_VAR_DEF(0x0055FC68, 0x180, S3D_EMITTER_GROUP [32], g_s3dGroups);
RE_VAR(0x0055FDE8, S3D_RUN_NODE [32], g_s3dRunNodes);
RE_VAR_DEF(0x0055FDE8, 0x180, S3D_RUN_NODE [32], g_s3dRunNodes);
RE_VAR(0x0055FFC0, S3D_START_NODE [32], g_s3dStartNodes);
RE_VAR_DEF(0x0055FFC0, 0x380, S3D_START_NODE [32], g_s3dStartNodes);
#define g_s3dNumGroups     RE_GLOBAL(0x0055FF68, u8)
#define g_s3dNumRunNodes   RE_GLOBAL(0x00560341, u8)
#define g_s3dNumStartNodes RE_GLOBAL(0x00560343, u8)
RE_VAR(0x0055FF70, SND_EMITTER, g_s3dTempEmitter);     // for one-shot sounds
RE_VAR_DEF(0x0055FF70, 0x48, SND_EMITTER, g_s3dTempEmitter);

#define TO127 0.007874016f      // 1 / 127

// ---------------------------------------------------------------- maths

// Rounds to single precision where the original stores a float: GCC may otherwise keep the wider value.
static inline f32 R32(double x)
{
    volatile f32 s = (f32)x;
    return s;
}

f32 __cdecl sndSqrt(f32 x)
{
    return R32(__builtin_sqrtl(R32(x)));
}
RE_HOOK(0x004FD290, sndSqrt);

void __fastcall sndApplyMatrix(const SND_FMATRIX* a, const SND_FVECTOR* v, SND_FVECTOR* out)
{
    out->x = R32((double)a->m[2] * v->z + (double)a->m[1] * v->y + (double)a->m[0] * v->x + a->t[0]);
    out->y = R32((double)a->m[5] * v->z + (double)a->m[3] * v->x + (double)a->m[4] * v->y + a->t[1]);
    out->z = R32((double)a->m[8] * v->z + (double)a->m[6] * v->x + (double)a->m[7] * v->y + a->t[2]);
}
RE_HOOK(0x004FD060, sndApplyMatrix);

// Scales v to length 1 and returns the old length (no check for zero).
double __fastcall sndNormalize(SND_FVECTOR* v)
{
    double x = v->x, y = v->y, z = v->z;
    double len = sndSqrt((f32)(x * x + y * y + z * z));
    double r = 1.0 / len;
    v->x = R32(r * v->x);
    v->y = R32(r * v->y);
    v->z = R32(r * v->z);
    return len;
}
RE_HOOK(0x004FD0C0, sndNormalize);

void __fastcall sndCrossProduct(SND_FVECTOR* out, const SND_FVECTOR* a, const SND_FVECTOR* b)
{
    out->x = (double)b->z * a->y - (double)a->z * b->y;
    out->y = (double)a->z * b->x - (double)b->z * a->x;
    out->z = (double)a->x * b->y - (double)b->x * a->y;
}
RE_HOOK(0x004FD110, sndCrossProduct);

// Inverse of an affine transform, by cofactors.
void __fastcall sndInvertMatrix(SND_FMATRIX* out, const SND_FMATRIX* in)
{
    const f32* m = in->m;
    double c0 = (double)m[4] * m[8] - (double)m[7] * m[5];
    double c1 = -((double)m[3] * m[8] - (double)m[6] * m[5]);
    double c2 = (double)m[7] * m[3] - (double)m[6] * m[4];
    f32 c2f = (f32)c2;
    double inv = 1.0 / (c2 * m[2] + c1 * m[1] + c0 * m[0]);
    f32 invf = (f32)inv;
    double o0 = inv * c0;
    f32 o0f = (f32)o0;
    out->m[0] = (f32)o0;
    double o3 = (double)invf * c1;
    out->m[3] = (f32)o3;
    double o6 = (double)invf * c2f;
    out->m[6] = (f32)o6;
    out->m[1] = (f32)-(((double)m[1] * m[8] - (double)m[7] * m[2]) * invf);
    out->m[4] = (f32)(((double)m[0] * m[8] - (double)m[6] * m[2]) * invf);
    out->m[7] = (f32)-(((double)m[7] * m[0] - (double)m[6] * m[1]) * invf);
    out->m[2] = (f32)(((double)m[1] * m[5] - (double)m[4] * m[2]) * invf);
    out->m[5] = (f32)-(((double)m[0] * m[5] - (double)m[3] * m[2]) * invf);
    out->m[8] = (f32)(((double)m[4] * m[0] - (double)m[3] * m[1]) * invf);
    out->t[0] = (f32)(-((double)o0f * in->t[0]) - (double)in->t[1] * out->m[1] - (double)in->t[2] * out->m[2]);
    out->t[1] = (f32)(-(o3 * in->t[0]) - (double)in->t[1] * out->m[4] - (double)in->t[2] * out->m[5]);
    out->t[2] = (f32)(-(o6 * in->t[0]) - (double)in->t[1] * out->m[7] - (double)out->m[8] * in->t[2]);
}
RE_HOOK(0x004FD150, sndInvertMatrix);

// ---------------------------------------------------------------- rooms

// Volume of the room's studio, or of the input into it, after the fade.
void __fastcall s3dSetRoomVolume(SND_ROOM* room)
{
    if (room->inputStudio == 0xff) {
        synthSetStudioVolume(room->studio, (u8)((room->fade * 127) >> 16));
    } else {
        room->input->vol = (u8)((room->inputVol * room->fade) >> 16);
        room->input->volAux = (u8)((room->inputVolAux * room->fade) >> 16);
    }
}
RE_HOOK(0x004F7060, s3dSetRoomVolume);

// Gives the room a free studio (0xff if there is none) and returns it.
u8 __fastcall sndAddRoom(SND_ROOM* room, const SAL_REVERB* reverb, u8 inputStudio, SND_STUDIO_INPUT* input)
{
    room->studio = 0xff;
    if (!g_sndActive) return room->studio;
    hwDisableIrq();
    u32 n = g_s3dNumStudios;
    u32 mask = g_s3dRoomMask;
    u32 full = ~(0xffffffffu << (n & 31));
    if ((mask & full) != full) {
        u32 i;
        for (i = 0; i < n; i++)
            if (!(mask & (1u << (i & 31)))) break;
        g_s3dRoomMask = mask | (1u << (i & 31));
        room->studio = (u8)(g_s3dStudioBase + i);
        room->next = g_s3dRoomRoot;
        if (g_s3dRoomRoot) g_s3dRoomRoot->prev = room;
        room->prev = NULL;
        g_s3dRoomRoot = room;
        room->flags = SND_ROOM_FADE_IN;
        room->fade = 0;
        room->reverb = reverb;
        room->inputStudio = inputStudio;
        synthActivateStudio(room->studio, 0);
        if (room->reverb) synthSetReverb(room->studio, room->reverb);
        if (room->inputStudio != 0xff) {
            room->input = input;
            room->inputVol = input->vol;
            room->inputVolAux = input->volAux;
            input->srcStudio = room->studio;
            room->input->volAux = 0;
            room->input->vol = 0;
            synthAddStudioInput(room->inputStudio, room->input);
        }
    }
    hwEnableIrq();
    return room->studio;
}
RE_HOOK(0x004F6090, sndAddRoom);

// The room fades out and is removed by s3dHandle.
u8 __fastcall sndRemoveRoom(SND_ROOM* room)
{
    if (!g_sndActive) return 0;
    hwDisableIrq();
    room->flags = (room->flags & 0x3fffffff) | SND_ROOM_FADE_OUT;
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004F61A0, sndRemoveRoom);

u32 __fastcall sndRoomIsActive(const SND_ROOM* room) { return room->studio != 0xff; }
RE_HOOK(0x004F61D0, sndRoomIsActive);

u32 __fastcall sndRoomIsFading(const SND_ROOM* room) { return (room->flags & 0xc0000000) != 0; }
RE_HOOK(0x004F61E0, sndRoomIsFading);

void __fastcall sndDoorToStudioInput(SND_STUDIO_INPUT* out, const SND_DOOR* door)
{
    double closed = (double)door->vol * (double)TO127;
    double f = (1.0 - closed) * door->open + closed;
    f32 k = (f32)((1.0 - (double)door->open) * door->filterScale);
    out->volAux = (u8)(s64)(door->volAux * f);
    out->vol = (u8)(s64)(f * 127.0f);
    if (door->filtered) {
        out->filter[0] = (s16)(s64)((double)door->filter[0] * k + (32767.0f - (double)k));
        out->filter[1] = (s16)(s64)((double)door->filter[1] * k);
        out->filter[2] = (s16)(s64)((double)door->filter[2] * k);
        out->filter[3] = (s16)(s64)((double)door->filter[3] * k);
    } else {
        out->filter[0] = 0x7fff;
        out->filter[1] = 0;
        out->filter[2] = 0;
        out->filter[3] = 0;
    }
}
RE_HOOK(0x004F61F0, sndDoorToStudioInput);

void __cdecl s3dHandleRooms(void)
{
    SND_ROOM* next;
    for (SND_ROOM* r = g_s3dRoomRoot; r; r = next) {
        next = r->next;
        if ((s32)r->flags < 0) {
            r->fade += 0x40000;
            if (r->fade >= 0x10000) {
                r->fade = 0x10000;
                r->flags &= 0x7fffffff;
            }
            s3dSetRoomVolume(r);
        }
        if (!(r->flags & SND_ROOM_FADE_OUT)) continue;
        r->fade -= 0x40000;
        if ((s32)r->fade > 0) {
            s3dSetRoomVolume(r);
            continue;
        }
        r->fade = 0;
        r->flags &= 0xbfffffff;
        if (r->prev) r->prev->next = r->next;
        else g_s3dRoomRoot = r->next;
        if (r->next) r->next->prev = r->prev;
        g_s3dRoomMask &= ~(1u << ((r->studio - g_s3dStudioBase) & 31));
        if (r->reverb) synthDisableReverb();
        synthDeactivateStudio(r->studio);
        r->studio = 0xff;
        r->flags = 0;
    }
}
RE_HOOK(0x004F6F70, s3dHandleRooms);

// ---------------------------------------------------------------- emitters

u8 __fastcall s3dClamp127(u8 v) { return v > 0x7f ? 0x7f : v; }
RE_HOOK(0x004F6990, s3dClamp127);
u16 __fastcall s3dClamp3FFF(u32 v) { return v > 0x3fff ? 0x3fff : (u16)v; }
RE_HOOK(0x004F69A0, s3dClamp3FFF);

// Volume summed over all listeners; pan, height and surround averaged; doppler of the last listener.
// The last three are left alone without listeners.
void __fastcall s3dCalcEmitter(SND_EMITTER* em, f32* vol, f32* doppler, f32* pan, f32* y, f32* span)
{
    f32 sumPan = 0.0f, sumY = 0.0f, sumSpan = 0.0f;
    u32 count = 0;
    *vol = 0.0f;
    *doppler = 1.0f;
    for (SND_LISTENER* li = g_s3dListenerRoot; li; li = li->next, count++) {
        double dx = (double)em->pos.x - li->pos.x;
        double dy = (double)em->pos.y - li->pos.y;
        double dz = (double)em->pos.z - li->pos.z;
        f32 dist = sndSqrt(R32(dz * dz + dy * dy + dx * dx));
        if (!(em->maxDis >= dist)) continue;
        double d = (double)dist / em->maxDis;
        double v = 1.0 - (d * em->comp + (1.0 - (double)em->comp)) * d;
        *vol = R32((((double)em->maxVol - em->minVol) * v + em->minVol) * li->vol + *vol);
        if (em->flags & SND_EMITTER_ASLEEP) continue;
        if ((em->flags & SND_EMITTER_DOPPLER) || (li->flags & SND_LISTENER_DOPPLER)) {
            double rx = (double)li->dir.x - em->dir.x;
            double ry = (double)li->dir.y - em->dir.y;
            double rz = (double)li->dir.z - em->dir.z;
            f32 rel = sndSqrt(R32(rz * rz + ry * ry + rx * rx));
            if (rel > 0.0f) {
                double nx = ((double)em->dir.x * (double)0.016666668f + em->pos.x) -
                            ((double)li->dir.x * (double)0.016666668f + li->pos.x);
                double ny = ((double)em->dir.y * (double)0.016666668f + em->pos.y) -
                            ((double)li->dir.y * (double)0.016666668f + li->pos.y);
                double nz = ((double)em->dir.z * (double)0.016666668f + em->pos.z) -
                            ((double)li->dir.z * (double)0.016666668f + li->pos.z);
                f32 next = sndSqrt(R32(nz * nz + ny * ny + nx * nx));
                if (next < dist) *doppler = R32((double)li->soundSpeed / ((double)li->soundSpeed - rel));
                else *doppler = R32((double)li->soundSpeed / ((double)rel + li->soundSpeed));
            }
        }
        if (dist == 0.0f) continue;
        SND_FVECTOR p;
        sndApplyMatrix(&li->mat, &em->pos, &p);
        double s;
        if (p.z < 0.0f) {
            if (-li->surroundDisBack < p.z) s = (double)p.z / li->surroundDisBack;
            else s = -1.0;
        } else {
            if (li->surroundDisFront > p.z) s = (double)p.z / li->surroundDisFront;
            else s = 1.0;
        }
        sumSpan = R32(sumSpan + s);
        if (p.x != 0.0f || p.y != 0.0f || p.z != 0.0f) sndNormalize(&p);
        sumPan = R32((double)p.x + sumPan);
        sumY = R32((double)p.y + sumY);
    }
    if (count) {
        double inv = 1.0 / (double)count;
        *pan = R32(sumPan * inv);
        *y = R32(sumY * inv);
        *span = R32(inv * sumSpan);
    }
}
RE_HOOK(0x004F65E0, s3dCalcEmitter);

// Passes the calculated values on to the emitter's voice.
void __fastcall s3dSetFXParams(SND_EMITTER* em, f32 vol, f32 pan, f32 y, f32 span, f32 doppler)
{
    u32 vid = em->vid;
    (void)y;
    double v = vol;
    if (em->flags & SND_EMITTER_FADE_IN) v *= em->fadeIn;
    synthFXSetVolume(vid, s3dClamp127((u8)(s64)(v * 127.0f)));
    synthFXSetPanning(vid, s3dClamp127((u8)(s64)(((double)pan + 1.0f) * 64.0f)));
    synthFXSetSurPanning(vid, s3dClamp127((u8)(s64)((1.0 - (double)span) * 64.0f)));
    synthFXSetDoppler(vid, s3dClamp3FFF((u32)(s64)((double)doppler * 8192.0f)));
}
RE_HOOK(0x004F68F0, s3dSetFXParams);

static inline u8 RoomStudio(const SND_ROOM* room) { return room ? room->studio : 0; }

// em == NULL: a one-shot sound at pos, returns its vid. Otherwise the emitter is linked in and
// started by s3dHandle; returns -1.
u32 __fastcall s3dAddEmitter(SND_EMITTER* em, const SND_FVECTOR* pos, const SND_FVECTOR* dir, f32 maxDis,
                             f32 comp, u32 flags, u16 fxId, u32 groupId, u8 maxVol, u8 minVol, SND_ROOM* room)
{
    hwDisableIrq();
    SND_EMITTER* e = em ? em : &g_s3dTempEmitter;
    e->flags = flags;
    e->pos = *pos;
    e->dir = *dir;
    e->maxDis = maxDis;
    e->fxId = fxId;
    e->groupId = groupId;
    e->comp = comp;
    e->maxVol = R32((double)maxVol * (double)TO127);
    e->room = room;
    e->minVol = R32((double)minVol * (double)TO127);
    if (em) {
        e->next = g_s3dEmitterRoot;
        if (g_s3dEmitterRoot) g_s3dEmitterRoot->prev = e;
        e->prev = NULL;
        g_s3dEmitterRoot = e;
        e->vid = 0xffffffff;
        e->flags |= SND_EMITTER_LINKED | SND_EMITTER_START;
        e->restartCnt = 0;
    } else if (!room || room->studio != 0xff) {
        f32 vol, doppler, pan, y, span;
        s3dCalcEmitter(e, &vol, &doppler, &pan, &y, &span);
        if (vol != 0.0f) {
            e->vid = sndFXStart(e->fxId, 0x7f, 0x40, RoomStudio(e->room));
            if (e->vid != 0xffffffff) {
                s3dSetFXParams(e, vol, pan, y, span, doppler);
                hwEnableIrq();
                return e->vid;
            }
        }
    }
    hwEnableIrq();
    return 0xffffffff;
}
RE_HOOK(0x004F6440, s3dAddEmitter);

// The group of a plain emitter is its sound: fxId | 0x80000000.
u32 __fastcall sndAddEmitter(SND_EMITTER* em, const SND_FVECTOR* pos, const SND_FVECTOR* dir, f32 maxDis,
                             f32 comp, u32 flags, u16 fxId, u8 maxVol, u8 minVol, SND_ROOM* room)
{
    if (!g_sndActive) return 0xffffffff;
    return s3dAddEmitter(em, pos, dir, maxDis, comp, flags, fxId, fxId | 0x80000000, maxVol, minVol, room);
}
RE_HOOK(0x004F63F0, sndAddEmitter);

u32 __fastcall sndAddEmitterEx(SND_EMITTER* em, const SND_FVECTOR* pos, const SND_FVECTOR* dir, f32 maxDis,
                               f32 comp, u32 flags, u16 fxId, u16 groupId, u8 maxVol, u8 minVol,
                               SND_ROOM* room)
{
    if (!g_sndActive) return 0xffffffff;
    return s3dAddEmitter(em, pos, dir, maxDis, comp, flags, fxId, groupId, maxVol, minVol, room);
}
RE_HOOK(0x004F69B0, sndAddEmitterEx);

// Returns 1. A new room takes the voice with it; in a room without a studio the emitter sleeps.
u8 __fastcall sndUpdateEmitter(SND_EMITTER* em, const SND_FVECTOR* pos, const SND_FVECTOR* dir, u8 maxVol,
                               SND_ROOM* room)
{
    if (!g_sndActive) return 0;
    hwDisableIrq();
    em->pos = *pos;
    em->dir = *dir;
    double max = (double)maxVol * (double)TO127;
    em->maxVol = R32(max);
    if (max < em->minVol) em->minVol = R32(max);
    if (em->room != room) {
        u32 vid = em->vid;
        if (vid != 0xffffffff) {
#ifdef RE_FIXES
            if (RoomStudio(room) != 0xff) {
                u32 id = vidGetInternalId(vid);
                if (id != 0xffffffff) hwSetVoiceStudio((u8)id, RoomStudio(room));
#else
            if (room->studio != 0xff) {                 // Quirk: no check for room == NULL
                u32 id = vidGetInternalId(vid);
                if (id != 0xffffffff) hwSetVoiceStudio((u8)id, room->studio);
#endif
            } else {
                synthFXKeyOff(vid);
                em->vid = 0xffffffff;
                em->flags |= SND_EMITTER_ASLEEP;
            }
        }
        em->room = room;
    }
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004F62F0, sndUpdateEmitter);

u8 __fastcall sndEmitterIsPlaying(const SND_EMITTER* em)
{
    if (!g_sndActive) return 0;
    return (em->flags >> 16) & 1;
}
RE_HOOK(0x004F63D0, sndEmitterIsPlaying);

u8 __cdecl sndEmitterStub(void) { return 0; }
RE_HOOK(0x004F63E0, sndEmitterStub);

// Unlinks, clears the state bits and keys its voice off.
void __fastcall s3dRemoveEmitter(SND_EMITTER* em)
{
    if (em->next) em->next->prev = em->prev;
    if (em->prev) em->prev->next = em->next;
    else g_s3dEmitterRoot = em->next;
    em->flags &= 0xffff;
    if (em->vid != 0xffffffff) synthFXKeyOff(em->vid);
}
RE_HOOK(0x004F6A30, s3dRemoveEmitter);

u8 __fastcall sndRemoveEmitter(SND_EMITTER* em)
{
    if (!g_sndActive) return 0;
    hwDisableIrq();
    s3dRemoveEmitter(em);
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004F6A00, sndRemoveEmitter);

u32 __fastcall sndCheckEmitter(const SND_EMITTER* em)
{
    u32 r = 0xffffffff;
    if (g_sndActive) {
        hwDisableIrq();
        if (em->flags & SND_EMITTER_LINKED) r = em->vid;
        hwEnableIrq();
    }
    return r;
}
RE_HOOK(0x004F6A70, sndCheckEmitter);

void __cdecl s3dRemoveAllEmitters(void)
{
    SND_EMITTER* next;
    for (SND_EMITTER* e = g_s3dEmitterRoot; e; e = next) {
        next = e->next;
        sndRemoveEmitter(e);
    }
}
RE_HOOK(0x004F6AA0, s3dRemoveAllEmitters);

// ---------------------------------------------------------------- listeners

// World to listener transform from the heading and the (negated) up vector.
void __fastcall s3dCalcListenerMatrix(SND_LISTENER* li)
{
    SND_FMATRIX m;
    sndCrossProduct(&li->right, &li->up, &li->heading);
    m.m[0] = li->right.x;
    m.m[3] = li->right.y;
    m.m[6] = li->right.z;
    m.m[1] = li->up.x;
    m.m[4] = li->up.y;
    m.m[7] = li->up.z;
    m.m[2] = li->heading.x;
    m.m[5] = li->heading.y;
    m.m[8] = li->heading.z;
    m.t[0] = li->pos.x;
    m.t[1] = li->pos.y;
    m.t[2] = li->pos.z;
    sndInvertMatrix(&li->mat, &m);
}
RE_HOOK(0x004F6B70, s3dCalcListenerMatrix);

u8 __fastcall sndUpdateListener(SND_LISTENER* li, const SND_FVECTOR* pos, const SND_FVECTOR* dir,
                                const SND_FVECTOR* heading, const SND_FVECTOR* up, u8 vol)
{
    if (!g_sndActive) return 0;
    hwDisableIrq();
    li->pos = *pos;
    li->dir = *dir;
    li->heading = *heading;
    li->up.x = -up->x;
    li->up.y = -up->y;
    li->up.z = -up->z;
    s3dCalcListenerMatrix(li);
    li->vol = (f32)((double)vol * (double)TO127);
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004F6AC0, sndUpdateListener);

u8 __fastcall sndAddListener(SND_LISTENER* li, const SND_FVECTOR* pos, const SND_FVECTOR* dir,
                             const SND_FVECTOR* heading, const SND_FVECTOR* up, f32 frontSurDis, f32 backSurDis,
                             f32 soundSpeed, u32 flags, u8 vol)
{
    if (!g_sndActive) return 0;
    hwDisableIrq();
    li->next = g_s3dListenerRoot;
    if (g_s3dListenerRoot) g_s3dListenerRoot->prev = li;
    li->prev = NULL;
    g_s3dListenerRoot = li;
    li->pos = *pos;
    li->dir = *dir;
    li->heading = *heading;
    li->up.x = -up->x;
    li->up.y = -up->y;
    li->up.z = -up->z;
    li->surroundDisFront = frontSurDis;
    li->surroundDisBack = backSurDis;
    li->soundSpeed = soundSpeed;
    s3dCalcListenerMatrix(li);
    li->flags = flags;
    li->vol = (f32)((double)vol * (double)TO127);
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004F6C00, sndAddListener);

u8 __fastcall sndRemoveListener(SND_LISTENER* li)
{
    if (!g_sndActive) return 0;
    hwDisableIrq();
    if (li->next) li->next->prev = li->prev;
    if (li->prev) li->prev->next = li->next;
    else g_s3dListenerRoot = li->next;
    hwEnableIrq();
    return 1;
}
RE_HOOK(0x004F6CF0, sndRemoveListener);

// ---------------------------------------------------------------- per frame

void __cdecl s3dClearGroupLists(void)
{
    g_s3dNumGroups = 0;
    g_s3dNumStartNodes = 0;
    g_s3dNumRunNodes = 0;
}
RE_HOOK(0x004F70A0, s3dClearGroupLists);

// Inserts a playing emitter into its group's run list, quietest first. Quirk: the number of groups is
// not limited here.
void __fastcall s3dAddRunning(SND_EMITTER* em, f32 vol)
{
    s32 g;
    for (g = 0; g < g_s3dNumGroups; g++)
        if (em->groupId == g_s3dGroups[g].groupId) break;
    if (g == g_s3dNumGroups) {
#ifdef RE_FIXES
        if (g_s3dNumGroups == 0x20)
            return;
#endif
        g_s3dGroups[g].startList = NULL;
        g_s3dGroups[g].runList = NULL;
        g_s3dGroups[g].groupId = em->groupId;
        g_s3dNumGroups++;
    }
#ifdef RE_FIXES
    if (g_s3dNumRunNodes == 0x20)
        return;
#endif
    S3D_RUN_NODE* prev = NULL;
    S3D_RUN_NODE* cur;
    for (cur = g_s3dGroups[g].runList; cur && !(cur->vol > vol); cur = cur->next) prev = cur;
    S3D_RUN_NODE* n = &g_s3dRunNodes[g_s3dNumRunNodes];
    if (prev) prev->next = n;
    else g_s3dGroups[g].runList = n;
    g_s3dNumRunNodes++;
    n->next = cur;
    n->vol = vol;
    n->em = em;
}
RE_HOOK(0x004F70C0, s3dAddRunning);

// Queues a start request, loudest first. 0 when the tables are full.
u8 __fastcall s3dAddStartRequest(SND_EMITTER* em, f32 vol, f32 pan, f32 y, f32 span, f32 doppler)
{
    s32 g;
    for (g = 0; g < g_s3dNumGroups; g++)
        if (em->groupId == g_s3dGroups[g].groupId) break;
    if (g == g_s3dNumGroups) {
        if (g_s3dNumGroups == 0x20) return 0;
        g_s3dGroups[g].startList = NULL;
        g_s3dGroups[g].runList = NULL;
        g_s3dGroups[g].groupId = em->groupId;
        g_s3dNumGroups++;
    }
    u8 num = g_s3dNumStartNodes;
    if (num == 0x20) return 0;
    S3D_START_NODE* n = &g_s3dStartNodes[num];
    S3D_START_NODE* cur = g_s3dGroups[g].startList;
    if (cur) {
        S3D_START_NODE* next = cur->next;
        while (next) {
            if (cur->vol < vol) break;
            cur = next;
            next = cur->next;
        }
        n->next = cur->next;
        cur->next = n;
    } else {
        g_s3dGroups[g].startList = n;
        n->next = cur;
    }
    n->vol = vol;
    n->pan = pan;
    n->unused = y;
    n->span = span;
    n->doppler = doppler;
    n->em = em;
    g_s3dNumStartNodes = num + 1;
    return 1;
}
RE_HOOK(0x004F71B0, s3dAddStartRequest);

// Starts queued emitters whose group has room, or that are louder than the quietest running one by
// more than 0.08: more than 0.15 starts at once, else after 20 frames.
void __cdecl s3dStartPending(void)
{
    for (s32 g = 0; g < g_s3dNumGroups; g++) {
        for (S3D_START_NODE* n = g_s3dGroups[g].startList; n; n = n->next) {
            S3D_RUN_NODE* run = g_s3dGroups[g].runList;
            if (run) {
                double diff = (double)n->vol - run->vol;
                if (diff <= (double)0.08f) continue;
                if (diff <= (double)0.15f) {
                    if (++n->em->restartCnt < 0x14) continue;
                } else {
                    n->em->restartCnt = 0;
                }
            }
            SND_EMITTER* em = n->em;
            if (!em->room || em->room->studio != 0xff) {
                em->vid = synthFXStart(em->fxId, 0x7f, 0x40, RoomStudio(em->room));
                if (em->vid != 0xffffffff) {
                    em->fadeIn = 0.0f;
                    em->flags |= SND_EMITTER_FADE_IN;
                    s3dSetFXParams(em, n->vol, n->pan, n->unused, n->span, n->doppler);
                    em->flags &= ~(u32)SND_EMITTER_START;
                    if (g_s3dGroups[g].runList) g_s3dGroups[g].runList = g_s3dGroups[g].runList->next;
                    continue;
                }
            }
            if (!(em->flags & SND_EMITTER_RESTART))
                em->flags = (em->flags & ~(u32)SND_EMITTER_START) | SND_EMITTER_REMOVE;
        }
    }
}
RE_HOOK(0x004F7300, s3dStartPending);

void __cdecl s3dHandle(void)
{
    f32 vol, doppler, pan, y, span;     // keep their values from one emitter to the next
    SND_EMITTER* next;
    s3dClearGroupLists();
    for (SND_EMITTER* em = g_s3dEmitterRoot; em; em = next) {
        next = em->next;
        if (em->flags & SND_EMITTER_REMOVE) {
            s3dRemoveEmitter(em);
            continue;
        }
        if (em->flags & (SND_EMITTER_START | SND_EMITTER_LIMITED)) s3dCalcEmitter(em, &vol, &doppler, &pan, &y, &span);

        if (em->flags & SND_EMITTER_ASLEEP) {
            if (em->room && em->room->studio == 0xff) continue;
            if (vol != 0.0f) em->flags = (em->flags & ~(u32)SND_EMITTER_ASLEEP) | SND_EMITTER_START;
            continue;
        }
        if (!(em->flags & SND_EMITTER_START)) {
            em->vid = sndFXCheck(em->vid);
            if (em->vid == 0xffffffff) em->flags |= (em->flags & SND_EMITTER_RESTART) ? SND_EMITTER_START : SND_EMITTER_REMOVE;
        } else if (vol == 0.0f && (em->flags & SND_EMITTER_SLEEP)) {
            em->flags = (em->flags & ~(u32)SND_EMITTER_START) | SND_EMITTER_ASLEEP;
        } else if (!(em->flags & SND_EMITTER_LIMITED)) {
            u8 started = 0;
            if (!em->room || em->room->studio != 0xff) {
                em->vid = synthFXStart(em->fxId, 0x7f, 0x40, RoomStudio(em->room));
                started = em->vid != 0xffffffff;
            }
            if (!started) {
                if (em->flags & SND_EMITTER_RESTART) continue;
                em->flags = (em->flags & ~(u32)SND_EMITTER_START) | SND_EMITTER_REMOVE;
            }
        } else if (s3dAddStartRequest(em, vol, pan, y, span, doppler)) {
            continue;
        }

        if (em->vid != 0xffffffff) {
            if (em->flags & SND_EMITTER_LIMITED) s3dAddRunning(em, vol);
            if (vol == 0.0f && (em->flags & SND_EMITTER_SLEEP)) {
                synthFXKeyOff(em->vid);
                em->vid = 0xffffffff;
                if (em->flags & SND_EMITTER_RESTART) {
                    em->flags |= SND_EMITTER_ASLEEP;
                } else {
                    em->flags |= SND_EMITTER_REMOVE;
                }
            } else {
                s3dSetFXParams(em, vol, pan, y, span, doppler);
            }
        }
        if (em->flags & SND_EMITTER_FADE_IN) {
            double fade = (double)em->fadeIn + (double)0.3f;
            em->fadeIn = R32(fade);
            if (!(fade < 1.0f)) em->flags &= ~(u32)SND_EMITTER_FADE_IN;
        }
    }
    s3dStartPending();
    s3dHandleRooms();
}
RE_HOOK(0x004F6D40, s3dHandle);

// ---------------------------------------------------------------- start-up

void __fastcall s3dSetStudios(u8 first, u8 num)
{
    g_s3dStudioBase = first;
    g_s3dNumStudios = num;
}
RE_HOOK(0x004F7440, s3dSetStudios);

void __cdecl s3dInit(void)
{
    g_s3dStudioBase = 1;
    g_s3dEmitterRoot = NULL;
    g_s3dListenerRoot = NULL;
    g_s3dRoomRoot = NULL;
    g_s3dRoomMask = 0;
    g_s3dNumStudios = 3;
}
RE_HOOK(0x004F7450, s3dInit);

void __cdecl s3dExit(void) {}
RE_HOOK(0x004F7480, s3dExit);
