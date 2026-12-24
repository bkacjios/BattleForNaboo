// MusyX voice management: public voice ids, the priority lists and the free list of the synth
// voices, allocation and stealing, legato retuning and the portamento pitch.
#include "musyx/lib.h"

#define g_maxMusicVoices   RE_GLOBAL(0x00628B10, u8)
#define g_maxSfxVoices     RE_GLOBAL(0x00620022, u8)
#define g_voiceAllocDisabled    RE_GLOBAL(0x00628B08, u8)

RE_VAR(0x00573C48, VID_LIST [64], g_vidNodes);
RE_VAR_DEF(0x00573C48, 0x400, VID_LIST [64], g_vidNodes);
RE_VAR(0x00573C38, VID_LIST*, g_vidRoot);   // sorted by vid
RE_VAR_DEF(0x00573C38, 4, VID_LIST*, g_vidRoot);
RE_VAR(0x00573C3C, VID_LIST*, g_vidFree);
RE_VAR_DEF(0x00573C3C, 4, VID_LIST*, g_vidFree);
#define g_vidNextId        RE_GLOBAL(0x00573C40, u32)

#define g_lastStarted      ((u8(*)[16])RE_ADDR(0x0061F6C0))       // [8][16] voice index
#define g_lastStartedFx    RE_ARRAY(0x0061F740, u8)               // [64]
#define g_prioNode         RE_ARRAY(0x0061F780, VOICE_PRIO_NODE)  // [64] per voice
#define g_prioHead         RE_ARRAY(0x0061FF20, u8)               // [256] per priority, 0xff none
#define g_prioFirst        RE_GLOBAL(0x0061F9F0, u16)             // lowest used priority
#define g_prioLink         RE_ARRAY(0x0061FB20, PRIO_LINK)        // [256]
#define g_freeNode         RE_ARRAY(0x0061FA00, VOICE_FREE_NODE)  // [64]
#define g_freeHead         RE_GLOBAL(0x00620020, u8)
#define g_freeTail         RE_GLOBAL(0x00620021, u8)
#define g_numMusicVoices   RE_GLOBAL(0x0061FB00, u8)              // allocated
#define g_numSfxVoices     RE_GLOBAL(0x0061FB01, u8)

// ---------------------------------------------------------------- public ids

void __cdecl vidInit(void)
{
    g_vidNextId = 0;
    g_vidRoot = NULL;
    g_vidFree = g_vidNodes;
    VID_LIST* prev = NULL;
    for (u32 i = 0; i < 64; i++) {
        g_vidNodes[i].prev = prev;
        if (prev) prev->next = &g_vidNodes[i];
        prev = &g_vidNodes[i];
    }
    prev->next = NULL;
}
RE_HOOK(0x004FB7A0, vidInit);

u32 __cdecl vidGetNext(void)
{
    u32 id;
    do id = g_vidNextId++; while (id == 0xffffffff);
    return id;
}
RE_HOOK(0x004FB950, vidGetNext);

VID_LIST* __fastcall vidFind(u32 vid)
{
    for (VID_LIST* n = g_vidRoot; n; n = n->next) {
        if (n->vid == vid) return n;
        if (n->vid > vid) break;
    }
    return NULL;
}
RE_HOOK(0x004FB990, vidFind);

u32 __fastcall vidGetInternalId(u32 vid)
{
    if (vid != 0xffffffff) {
        VID_LIST* n = vidFind(vid);
        if (n) return n->root;
    }
    return 0xffffffff;
}
RE_HOOK(0x004FB970, vidGetInternalId);

// Unlinks a voice from its chain; the id goes to the next voice or is freed with the last one.
void __fastcall vidRemoveVoiceReferences(SYNTH_VOICE* sv)
{
    voiceResetLastStarted(sv);
    if (sv->vid == 0xffffffff) return;
    if (sv->parentVid != 0xffffffff) {
        g_synthVoice[sv->parentVid & 0xff].childVid = sv->childVid;
        if (sv->childVid != 0xffffffff) g_synthVoice[sv->childVid & 0xff].parentVid = sv->parentVid;
    } else if (sv->childVid != 0xffffffff) {
        sv->vidList->root = sv->childVid;
        g_synthVoice[sv->childVid & 0xff].parentVid = 0xffffffff;
        g_synthVoice[sv->childVid & 0xff].vidList = sv->vidList;
    } else {
        VID_LIST* n = sv->vidList;
        if (n->prev) n->prev->next = n->next;
        else g_vidRoot = n->next;
        if (sv->vidList->next) sv->vidList->next->prev = sv->vidList->prev;
        sv->vidList->next = g_vidFree;
        if (g_vidFree) g_vidFree->prev = sv->vidList;
        sv->vidList->prev = NULL;
        g_vidFree = sv->vidList;
    }
}
RE_HOOK(0x004FB7E0, vidRemoveVoiceReferences);

// A new public id for a chain starting at this voice; -1 if there is no node left.
u32 __fastcall vidMakeRoot(SYNTH_VOICE* sv)
{
    u32 id = vidGetNext();
    VID_LIST* prev = NULL;
    VID_LIST* cur;
    for (cur = g_vidRoot; cur; cur = cur->next) {
        if (cur->vid > id) break;
        if (cur->vid == id) id = vidGetNext();
        prev = cur;
    }
    VID_LIST* node = g_vidFree;
    if (!node) return 0xffffffff;
    g_vidFree = node->next;
    if (g_vidFree) g_vidFree->prev = NULL;
    if (prev) prev->next = node;
    else g_vidRoot = node;
    node->prev = prev;
    node->next = cur;
    if (cur) cur->prev = node;
    node->vid = id;
    node->root = sv->vid;
    sv->vidList = node;
    return id;
}
RE_HOOK(0x004FB8D0, vidMakeRoot);

// ---------------------------------------------------------------- last started voice per channel

u8 __fastcall voiceIsLastStarted(SYNTH_VOICE* sv)
{
    if (sv->vid != 0xffffffff && sv->midi != 0xff) {
        u8 v = (u8)sv->vid;
        if (sv->midiSet == 0xff) {
            if (g_lastStartedFx[v] == v) return 1;
        } else if (g_lastStarted[sv->midiSet][sv->midi] == v) {
            return 1;
        }
    }
    return 0;
}
RE_HOOK(0x004FD2B0, voiceIsLastStarted);

void __fastcall voiceSetLastStarted(SYNTH_VOICE* sv)
{
    if (sv->vid == 0xffffffff || sv->midi == 0xff) return;
    u8 v = (u8)sv->vid;
    if (sv->midiSet == 0xff) g_lastStartedFx[v] = v;
    else g_lastStarted[sv->midiSet][sv->midi] = v;
}
RE_HOOK(0x004FD310, voiceSetLastStarted);

void __fastcall voiceResetLastStarted(SYNTH_VOICE* sv)
{
    if (sv->vid == 0xffffffff || sv->midi == 0xff) return;
    u8 v = (u8)sv->vid;
    u8* p = sv->midiSet == 0xff ? &g_lastStartedFx[v] : &g_lastStarted[sv->midiSet][sv->midi];
    if (*p == v) *p = 0xff;
}
RE_HOOK(0x004FD360, voiceResetLastStarted);

void __cdecl voiceInitLastStarted(void)
{
    for (u32 i = 0; i < 8 * 16; i++) g_lastStarted[i / 16][i % 16] = 0xff;
    for (u32 i = 0; i < 64; i++) g_lastStartedFx[i] = 0xff;
}
RE_HOOK(0x004FD3B0, voiceInitLastStarted);

// ---------------------------------------------------------------- priority lists

void __fastcall voiceSetPriority(SYNTH_VOICE* sv, u8 prio)
{
    u8 v = (u8)sv->vid;
    VOICE_PRIO_NODE* node = &g_prioNode[v];
    if (node->used == 1) {
        if (sv->prio == prio) return;
        voiceRemovePriority(sv);
    }
    node->used = 1;
    node->prev = 0xff;
    node->next = g_prioHead[prio];
    if (g_prioHead[prio] != 0xff) {
        g_prioNode[g_prioHead[prio]].prev = v;
    } else if (g_prioFirst == 0xffff) {
        g_prioLink[prio].next = 0xffff;
        g_prioLink[prio].prev = 0xffff;
        g_prioFirst = prio;
    } else if (prio >= g_prioFirst) {
        u16 last = 0;
        u16 cur = g_prioFirst;
        while (cur != 0xffff && cur <= prio) {
            last = cur;
            cur = g_prioLink[cur].next;
        }
        g_prioLink[last].next = prio;
        g_prioLink[prio].prev = last;
        g_prioLink[prio].next = cur;
        if (cur != 0xffff) g_prioLink[cur].prev = prio;
    } else {
        g_prioLink[prio].next = g_prioFirst;
        g_prioLink[prio].prev = 0xffff;
        g_prioFirst = prio;
        g_prioLink[g_prioLink[prio].next].prev = prio;
    }
    g_prioHead[prio] = v;
    sv->prio = prio;
}
RE_HOOK(0x004FB9B0, voiceSetPriority);

void __fastcall voiceRemovePriority(SYNTH_VOICE* sv)
{
    VOICE_PRIO_NODE* node = &g_prioNode[sv->vid & 0xff];
    if (node->used != 1) return;
    if (node->prev != 0xff) g_prioNode[node->prev].next = node->next;
    else g_prioHead[sv->prio] = node->next;
    if (node->next != 0xff) {
        g_prioNode[node->next].prev = node->prev;
    } else if (node->prev == 0xff) {
        PRIO_LINK* link = &g_prioLink[sv->prio];
        if (link->prev != 0xffff) g_prioLink[link->prev].next = link->next;
        else g_prioFirst = link->next;
        if (link->next != 0xffff) g_prioLink[link->next].prev = link->prev;
    }
    node->used = 0;
}
RE_HOOK(0x004FBB10, voiceRemovePriority);

// ---------------------------------------------------------------- allocation

// A voice for a new sound of `allocId`, or -1. A sound at its limit of `maxVoices` replaces its own
// oldest voice of the lowest priority. Otherwise a free voice is taken unless the pool (music or
// effects) is full, then the oldest voice of the lowest priority not above `prio`.
u32 __fastcall voiceAllocate(u8 prio, u8 maxVoices, u16 allocId, u8 isFX)
{
    if (g_voiceAllocDisabled) return 0xffffffff;
    u8 poolMax = isFX ? g_maxSfxVoices : g_maxMusicVoices;
    u8 poolNum = isFX ? g_numSfxVoices : g_numMusicVoices;
    u8 poolFull = poolNum >= poolMax && g_synthNumVoices > poolMax;
    s32 best = -1;

    if (poolMax > maxVoices) {
        s32 count = 0;
        u16 p = g_prioFirst;
        while (p != 0xffff && p <= prio && best == -1) {
            for (u32 v = g_prioHead[p]; v != 0xff; v = g_prioNode[v].next) {
                SYNTH_VOICE* sv = &g_synthVoice[v];
                if (sv->blocked || sv->allocId != allocId) continue;
                count++;
                if ((!poolFull || sv->isFX == isFX) && !(sv->flags & VOICE_START)
                    && (best == -1 || sv->age < g_synthVoice[best].age))
                    best = v;
            }
            p = g_prioLink[p].next;
        }
        while (p != 0xffff && count < maxVoices) {
            for (u32 v = g_prioHead[p]; v != 0xff; v = g_prioNode[v].next)
                if (!g_synthVoice[v].blocked && g_synthVoice[v].allocId == allocId) count++;
            p = g_prioLink[p].next;
        }
        if (count >= maxVoices) goto take;
    }

    best = -1;
    if (g_freeHead != 0xff && !poolFull) {
        best = g_freeHead;
    } else {
        u16 p = g_prioFirst;
        if (prio < p) return 0xffffffff;
        while (p != 0xffff && p <= prio && best == -1) {
            for (u32 v = g_prioHead[p]; v != 0xff; v = g_prioNode[v].next) {
                SYNTH_VOICE* sv = &g_synthVoice[v];
                if (!sv->blocked && (!poolFull || sv->isFX == isFX) && !(sv->flags & VOICE_START)
                    && (best == -1 || g_synthVoice[best].age > sv->age))
                    best = v;
            }
            p = g_prioLink[p].next;
        }
        if (best == -1) return 0xffffffff;
    }
    if (g_synthVoice[best].prio > prio) return 0xffffffff;

take:
    if (best == -1) return 0xffffffff;
    VOICE_FREE_NODE* node = &g_freeNode[best];
    if (node->free == 1) {
        if (node->prev != 0xff) g_freeNode[node->prev].next = node->next;
        else g_freeHead = node->next;
        if (node->next != 0xff) g_freeNode[node->next].prev = node->prev;
        if ((u32)best == g_freeTail) g_freeTail = node->prev;
        node->free = 0;
    } else if (g_synthVoice[best].isFX) {
        g_numSfxVoices--;
    } else {
        g_numMusicVoices--;
    }
    if (isFX) g_numSfxVoices++;
    else g_numMusicVoices++;
    return best;
}
RE_HOOK(0x004FBBE0, voiceAllocate);

void __fastcall voiceFree(SYNTH_VOICE* sv)
{
    voiceRemovePriority(sv);
    u8 v = (u8)sv->vid;
    sv->macStart = NULL;
    sv->prio = 0;
    VOICE_FREE_NODE* node = &g_freeNode[v];
    if (node->free == 0) {
        node->free = 1;
        node->next = 0xff;
        if (g_freeHead != 0xff) {
            node->prev = g_freeTail;
            g_freeNode[g_freeTail].next = v;
        } else {
            node->prev = 0xff;
            g_freeHead = v;
        }
        g_freeTail = v;
        if (sv->isFX) g_numSfxVoices--;
        else g_numMusicVoices--;
    }
    sv->vid = 0xffffffff;
}
RE_HOOK(0x004FBFB0, voiceFree);

void __cdecl voiceInitPriorities(void)
{
    for (u32 i = 0; i < g_synthNumVoices; i++)
        g_prioNode[i].used = 0;
    for (u32 i = 0; i < 256; i++)
        g_prioHead[i] = 0xff;
    g_prioFirst = 0xffff;
}
RE_HOOK(0x004FC070, voiceInitPriorities);

void __cdecl voiceInitFreeList(void)
{
    u32 n = g_synthNumVoices;
    for (u32 i = 0; i < n; i++) {
        g_freeNode[i].free = 1;
        g_freeNode[i].prev = (u8)(i - 1);
        g_freeNode[i].next = (u8)(i + 1);
    }
    g_freeNode[0].prev = 0xff;
    g_freeNode[(s32)n - 1].next = 0xff;
    g_freeHead = 0;
    g_freeTail = (u8)(n - 1);
}
RE_HOOK(0x004FC0B0, voiceInitFreeList);

void __cdecl voiceInit(void)
{
    voiceInitFreeList();
    voiceInitPriorities();
    g_numSfxVoices = 0;
    g_numMusicVoices = 0;
}
RE_HOOK(0x004FC050, voiceInit);

// Reserves a voice for a stream; `prio` is what it may steal.
u32 __fastcall voiceBlock(u8 prio)
{
    u32 v = voiceAllocate(prio, 0xff, 0xffff, 1);
    if (v != 0xffffffff) {
        SYNTH_VOICE* sv = &g_synthVoice[v];
        sv->blocked = 1;
        sv->isFX = 1;
        vidRemoveVoiceReferences(sv);
        sv->vid = v | 0xffffff00;
        if (hwIsActive((u8)v)) hwBreak((u8)v);
        sv->macStart = NULL;
        voiceSetPriority(sv, prio);
    }
    return v;
}
RE_HOOK(0x004FC110, voiceBlock);

void __fastcall voiceUnblock(u32 v)
{
    if (v == 0xffffffff) return;
    if (hwIsActive((u8)v)) hwBreak((u8)v);
    g_synthVoice[v].vid = v;
    voiceFree(&g_synthVoice[v]);
    g_synthVoice[v].blocked = 0;
}
RE_HOOK(0x004FC190, voiceUnblock);

void __fastcall voiceKill(SYNTH_VOICE* sv)
{
    vidRemoveVoiceReferences(sv);
    sv->age = 0;
    sv->flags &= ~(VOICE_HW_BUSY | VOICE_START);
    voiceFree(sv);
}
RE_HOOK(0x004FC240, voiceKill);

// Stops every voice of a public id at once; -1 if none was alive.
u32 __fastcall synthKillVoicesByVid(u32 vid)
{
    u32 result = 0xffffffff;
    if (!g_sndActive) return result;
    u32 id = vidGetInternalId(vid);
    while (id != 0xffffffff) {
        SYNTH_VOICE* sv = &g_synthVoice[id & 0xff];
        u32 next = sv->childVid;
        if (sv->vid == id) {
            if (sv->macStart) voiceKill(sv);
            hwStopIfActive((u8)id);
            result = 0;
        }
        id = next;
    }
    return result;
}
RE_HOOK(0x004FC1D0, synthKillVoicesByVid);

void __fastcall synthKillAllVoices(u8 musicOnly)
{
    for (s32 i = 0; i < (s32)g_synthNumVoices; i++) {
        SYNTH_VOICE* sv = &g_synthVoice[i];
        if (sv->macStart) {
            if (musicOnly && sv->isFX) continue;
            voiceKill(sv);
            sv->macStart = NULL;
            sv->flags &= ~(VOICE_HW_BUSY | VOICE_START);
        }
        hwStopIfActive((u8)i);
    }
}
RE_HOOK(0x004FC260, synthKillAllVoices);

// ---------------------------------------------------------------- legato

// Gives the channel's sounding voices the new key and chains them under one new public id.
u32 __fastcall synthLegatoRetune(u8 key, u8 midi, u8 midiSet)
{
    u32 newVid = 0xffffffff;
    u32 prevId = 0;
    SYNTH_VOICE* last;
    for (u32 i = 0; i < g_synthNumVoices; i++) {
        SYNTH_VOICE* sv = &g_synthVoice[i];
        if (sv->vid == 0xffffffff || sv->midi != midi || sv->midiSet != midiSet || !(sv->flags & VOICE_PLAYING))
            continue;
        if ((sv->flags & VOICE_KEYOFF) && !(sv->flags & VOICE_SUSTAINED)) continue;
        if (!hwIsActive((u8)i)) continue;
        last = sv;
        sv->portCurPitch = (sv->curNote << 16) + sv->detune * 0x10000 / 100;
        sv->lastNote = (u8)sv->curNote;
        sv->curNote = (u16)((u8)sv->curNote - (u8)sv->orgNote + key);
        sv->orgNote = key;
        sv->flags |= VOICE_LEGATO;
        sv->detune = 0;
        sv->portTime = 0;
        vidRemoveVoiceReferences(sv);
        if (newVid == 0xffffffff) {
            sv->childVid = 0xffffffff;
            sv->parentVid = 0xffffffff;
            newVid = vidMakeRoot(sv);
        } else {
            g_synthVoice[prevId & 0xff].childVid = sv->vid;
            sv->parentVid = prevId;
        }
        prevId = sv->vid;
    }
    if (newVid != 0xffffffff) {
        voiceSetLastStarted(last);
        inpSetMidiLastNote(last->midi, last->midiSet, (u8)last->curNote);
    }
    return newVid;
}
RE_HOOK(0x004F9550, synthLegatoRetune);

// With the channel in portamento the running voices are retuned instead of a new one started; -1 if not.
u32 __fastcall synthTryLegato(u8 key, u8 midi, u8 midiSet)
{
    if (midi != 0xff && inpGetMidiPortaFlag(midi, midiSet)) {
        u32 r = synthLegatoRetune(key & 0x7f, midi, midiSet);
        if (r != 0xffffffff) return r;
    }
    return 0xffffffff;
}
RE_HOOK(0x004F9510, synthTryLegato);
