// MusyX sound start. A sound id is a macro, a keymap (0x4000: one sound per key) or a layer
// (0x8000: several sounds at once, chained under one public id). The first argument of the start
// functions is id << 16 | priority << 8 | max voices.
#include "musyx/lib.h"

static inline s32 Clamp(s32 v, s32 max) { return v > max ? max : (v < 0 ? 0 : v); }

// Allocates a voice for a macro. Bit 7 of the key: a sound effect with its own controllers. Returns the
// internal voice id, or with newVid a public id; -1 on failure.
u32 __fastcall macStart(u32 idPrioMax, u16 allocId, u8 key, u8 vol, u8 pan, u8 midi, u8 midiSet, u16 step,
                        u8 trackId, u8 newVid, u8 vGroup, u8 studio)
{
    u16 id = (u16)(idPrioMax >> 16);
    u8 prio = (u8)(idPrioMax >> 8);
    MAC_CMD* macro = dataGetMacro(id);
    if (!macro) return 0xffffffff;
    u32 v = voiceAllocate(prio, (u8)idPrioMax, allocId, key >> 7);
    if (v == 0xffffffff) return 0xffffffff;
    SYNTH_VOICE* sv = &g_synthVoice[v];
    vidRemoveVoiceReferences(sv);
    sv->flags = (sv->flags & VOICE_PLAYING) | VOICE_START;
    if (hwIsActive((u8)v)) sv->flags |= VOICE_HW_BUSY;
    sv->waitTime = 0;
    if (key & 0x80) {
        sv->isFX = 1;
        key &= 0x7f;
        inpResetMidiCtrl((u8)v, 0xff);
        sv->orgMidi = (u8)v;
        sv->orgMidiSet = 0xff;
    } else {
        sv->isFX = 0;
        sv->orgMidi = midi;
        sv->orgMidiSet = midiSet;
    }
    sv->macStart = macro;
    sv->macroId = id;
    sv->macPC = macro + step;
    sv->curNote = key;
    sv->orgNote = key;
    sv->allocId = allocId;
    sv->orgTrackId = trackId;
    sv->orgVol = vol;
    sv->childVid = 0xffffffff;
    sv->parentVid = 0xffffffff;
    sv->orgPan = pan;
    sv->orgVGroup = vGroup;
    sv->orgStudio = studio;
    sv->age = 0x75300000;
    sv->ageSpeed = 0x400;
    sv->detune = 0;
    sv->retMacStart = NULL;
    sv->vid = (u32)id << 16 | (u32)key << 8 | v;
    voiceSetPriority(sv, prio);
    if (newVid) return vidMakeRoot(sv);
    return sv->vid;
}
RE_HOOK(0x004FF0B0, macStart);

// Starts the layer entries whose key range holds the key.
u32 __fastcall synthStartLayer(u32 idPrioMax, u16 allocId, u8 key, u8 vol, u8 pan, u8 midi, u8 midiSet,
                               u16 step, u8 trackId, u8 vGroup, u8 studio)
{
    u32 root = 0xffffffff;
    u32 last = 0;
    u16 count;
    LAYER_ENTRY* e = dataGetLayer((u16)(idPrioMax >> 16), &count);
    if (!e) return root;
    for (s32 i = 0; i < (s32)count; i++, e++) {
        if (e->id == 0xffff) continue;
        u8 k = key & 0x7f;
        if (e->keyLow > k || e->keyHigh < k) continue;
        u8 newKey = (u8)Clamp(e->transpose + (key & 0x7f), 0x7f);
        u32 r = synthTryLegato(newKey, midi, midiSet);
        if (r != 0xffffffff) return r;
        u8 epan;
        if (e->pan & 0x80) epan = 0x80;
        else epan = (u8)Clamp(e->pan + pan - 0x40, 0x7f);
        u8 evol = (u8)((e->volume * vol) / 0x7f);
        u8 prio = (u8)Clamp((u8)(idPrioMax >> 8) + e->prioOffset, 0xff);
        if (e->id & 0xc000) continue;
        u32 v = macStart((u32)e->id << 16 | (u32)prio << 8 | (u8)idPrioMax, allocId, newKey | (key & 0x80), evol,
                         epan, midi, midiSet, step, trackId, 0, vGroup, studio);
        if (root == 0xffffffff) {
            if (v != 0xffffffff) {
                root = vidMakeRoot(&g_synthVoice[v & 0xff]);
                last = v;
            }
        } else if (v != 0xffffffff) {
            g_synthVoice[last & 0xff].childVid = v;
            g_synthVoice[v & 0xff].parentVid = last;
            last = v;
        }
    }
    return root;
}
RE_HOOK(0x004F96C0, synthStartLayer);

u32 __fastcall synthStartSound(u32 idPrioMax, u8 key, u8 vol, u8 pan, u8 midi, u8 midiSet, u16 step, u16 trackId,
                               u8 vGroup, s16 prioOffset, u8 studio)
{
    u16 id = (u16)(idPrioMax >> 16);
    s32 prio = Clamp((u8)(idPrioMax >> 8) + prioOffset, 0xff);
    idPrioMax = (idPrioMax & 0xffff00ff) | (u32)prio << 8;
    switch (id & 0xc000) {
    case 0: {
        u32 r = synthTryLegato(key, midi, midiSet);
        if (r != 0xffffffff) return r;
        return macStart(idPrioMax, id, key, vol, pan, midi, midiSet, step, (u8)trackId, 1, vGroup, studio);
    }
    case 0x4000: {
        KEYMAP_ENTRY* map = dataGetKeymap(id);
        if (!map) return 0xffffffff;
        u8 k = key & 0x7f;
        KEYMAP_ENTRY* e = &map[k];
        u16 sub = e->id;
        if (sub == 0xffff) return 0xffffffff;
        if (e->pan & 0x80) pan = 0x80;
#ifdef RE_FIXES
        else pan = (u8)Clamp(e->pan + pan - 0x40, 0x7f);
#else
        else pan = (u8)Clamp(map[key].pan + pan - 0x40, 0x7f);     // Quirk: indexed with bit 7 of the key
#endif
        u8 newKey = (u8)Clamp((key & 0x7f) + e->transpose, 0x7f);
        prio = Clamp(prio + e->prioOffset, 0xff);
        u32 packed = (u32)sub << 16 | (u32)prio << 8 | (u8)idPrioMax;
        if (sub & 0xc000)
            return synthStartLayer(packed, id, newKey | (key & 0x80), vol, pan, midi, midiSet, step, (u8)trackId,
                                   vGroup, studio);
        u32 r = synthTryLegato(newKey, midi, midiSet);
        if (r != 0xffffffff) return r;
        return macStart(packed, id, newKey | (key & 0x80), vol, pan, midi, midiSet, step, (u8)trackId, 1, vGroup,
                        studio);
    }
    case 0x8000:
        return synthStartLayer(idPrioMax, id, key, vol, pan, midi, midiSet, step, (u8)trackId, vGroup, studio);
    default:
        return 0xffffffff;
    }
}
RE_HOOK(0x004F98F0, synthStartSound);
