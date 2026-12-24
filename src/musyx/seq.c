// MusyX sequencer (SNG song player), 0x004F7490-0x004F8FB0.
// 8 slots (g_seqInstance); every slot has 64 tracks (list of pattern starts), 64 pattern players
// and two note lists. seqHandle runs once per mixed block; the handlers it calls work on the slot
// in g_seqCur. The sndSeq* entry points take the mixer lock, the seq* functions do not.
// Ids: a seqId names a slot through seqAllocId; bit 31 marks the id of a crossfade that has not
// started its second song yet (pendingFade of the slot of the first song).
#include "musyx/lib.h"

RE_VAR(0x00560348, SEQ_NOTE*, g_seqNoteFreeList);
RE_VAR_DEF(0x00560348, 4, SEQ_NOTE*, g_seqNoteFreeList);
#define g_seqNextId         RE_GLOBAL(0x0056034C, u32)
#define g_seqCurFadingOut   RE_GLOBAL(0x00560350, u8)
#define g_seqCurSlot        RE_GLOBAL(0x00560354, u32)
RE_VAR(0x00560358, SEQ_NOTE [256], g_seqNotePool);
RE_VAR_DEF(0x00560358, 0x1800, SEQ_NOTE [256], g_seqNotePool);
RE_VAR(0x00561B58, SEQ_INSTANCE*, g_seqCur);
RE_VAR_DEF(0x00561B58, 4, SEQ_INSTANCE*, g_seqCur);
RE_VAR(0x00561B60, SEQ_INSTANCE [8], g_seqInstance);
RE_VAR_DEF(0x00561B60, 0x7FC0, SEQ_INSTANCE [8], g_seqInstance);

void __fastcall seqSetProgram(SEQ_INSTANCE* seq, u8 prog, u8 channel);
void __fastcall seqCrossFade(SND_CROSSFADE* cf, u32* newSeqId, u8 unlocked);
u32  __fastcall seqAllocId(u32 slot);

#define LOCKED(call)        \
    do {                    \
        if (g_sndActive) {  \
            hwDisableIrq(); \
            call;           \
            hwEnableIrq();  \
        }                   \
    } while (0)

// seqId -> slot index (bit 31 kept), -1 if unknown.
u32 __fastcall seqGetPrivateId(u32 seqId)
{
    for (u32 i = 0; i < 8; i++)
        if (g_seqInstance[i].isFree == 0 && g_seqInstance[i].seqId == (seqId & 0x7fffffff))
            return i | (seqId & 0x80000000);
    return 0xffffffff;
}
RE_HOOK(0x004F7950, seqGetPrivateId);

u8 __fastcall sndSeqCheck(u32 seqId)
{
    if (!g_sndActive) return 0;
    return seqGetPrivateId(seqId) != 0xffffffff;
}
RE_HOOK(0x004F79A0, sndSeqCheck);

// Returns the active and released note lists to the free pool.
void __fastcall seqFreeNoteLists(SEQ_INSTANCE* seq)
{
    SEQ_NOTE* n = seq->activeNotes;
    if (n) {
        while (n->next) n = n->next;
        if (g_seqNoteFreeList) {
            n->next = g_seqNoteFreeList;
            g_seqNoteFreeList->prev = n;
        }
        g_seqNoteFreeList = seq->activeNotes;
        seq->activeNotes = 0;
    }
    n = seq->releasedNotes;
    if (n) {
        while (n->next) n = n->next;
        if (g_seqNoteFreeList) {
            n->next = g_seqNoteFreeList;
            g_seqNoteFreeList->prev = n;
        }
        g_seqNoteFreeList = seq->releasedNotes;
        seq->releasedNotes = 0;
    }
}
RE_HOOK(0x004F7A40, seqFreeNoteLists);

// Kills the voices of all notes.
void __fastcall seqKillNotes(SEQ_INSTANCE* seq)
{
    for (SEQ_NOTE* n = seq->activeNotes; n; n = n->next) synthKillVoicesByVid(n->vid);
    for (SEQ_NOTE* n = seq->releasedNotes; n; n = n->next) synthKillVoicesByVid(n->vid);
}
RE_HOOK(0x004F7AD0, seqKillNotes);

// Stops processing and kills the notes; a pending id sets the "start paused" flag.
void __fastcall seqPause(u32 seqId)
{
    u32 s = seqGetPrivateId(seqId);
    if (s == 0xffffffff) return;
    if (!(s & 0x80000000)) {
        SEQ_INSTANCE* q = &g_seqInstance[s];
        if (q->playing && !q->isFree) {
            q->playing = 0;
            seqKillNotes(q);
            seqFreeNoteLists(q);
        }
    } else {
        SEQ_INSTANCE* p = &g_seqInstance[s & 0x7fffffff];
        if (p->playing && !p->isFree) p->pendingFade.flags |= SND_CROSSFADE_PAUSE2;
    }
}
RE_HOOK(0x004F79C0, seqPause);

// Stops and frees the slot; a pending id cancels the crossfade's second song.
void __fastcall seqStop(u32 seqId)
{
    u32 s = seqGetPrivateId(seqId);
    if (s == 0xffffffff) return;
    if (!(s & 0x80000000)) {
        SEQ_INSTANCE* q = &g_seqInstance[s];
        if (q->playing && !q->isFree) {
            q->playing = 0;
            seqKillNotes(q);
            seqFreeNoteLists(q);
        }
        q->isFree = 1;
    } else {
        SEQ_INSTANCE* p = &g_seqInstance[s & 0x7fffffff];
        if (p->playing && !p->isFree) p->pendingFadeResult = 0;
    }
}
RE_HOOK(0x004F7B30, seqStop);

void __fastcall sndSeqStop(u32 seqId)
{
    LOCKED(seqStop(seqId));
}
RE_HOOK(0x004F7BC0, sndSeqStop);

void __cdecl seqStopAll(void)
{
    for (u32 i = 0; i < 8; i++) seqStop(g_seqInstance[i].seqId);
}
RE_HOOK(0x004F7BE0, seqStopAll);

// Tempo scale, 8.8.
void __fastcall seqSpeed(u32 seqId, u16 speed)
{
    u32 s = seqGetPrivateId(seqId);
    if (s == 0xffffffff) return;
    if (!(s & 0x80000000)) {
        g_seqInstance[s].speed = speed;
    } else {
        SEQ_INSTANCE* p = &g_seqInstance[s & 0x7fffffff];
        p->pendingFade.speed2 = speed;
        p->pendingFade.flags |= SND_CROSSFADE_SPEED;
    }
}
RE_HOOK(0x004F7C40, seqSpeed);

void __fastcall sndSeqSpeed(u32 seqId, u16 speed)
{
    LOCKED(seqSpeed(seqId, speed));
}
RE_HOOK(0x004F7C90, sndSeqSpeed);

// Resumes a paused sequence.
void __fastcall seqContinue(u32 seqId)
{
    u32 s = seqGetPrivateId(seqId);
    if (s == 0xffffffff) return;
    if (!(s & 0x80000000)) g_seqInstance[s].playing = 1;
    else g_seqInstance[s & 0x7fffffff].pendingFade.flags &= (u8)~SND_CROSSFADE_PAUSE2;
}
RE_HOOK(0x004F7CC0, seqContinue);

void __fastcall sndSeqContinue(u32 seqId)
{
    LOCKED(seqContinue(seqId));
}
RE_HOOK(0x004F7D00, sndSeqContinue);

// 64 track enable bits (a set bit plays the track).
void __fastcall seqMute(u32 seqId, u32 mask0, u32 mask1)
{
    u32 s = seqGetPrivateId(seqId);
    if (s == 0xffffffff) return;
    if (!(s & 0x80000000)) {
        g_seqInstance[s].trackEnable[0] = mask0;
        g_seqInstance[s].trackEnable[1] = mask1;
    } else {
        SEQ_INSTANCE* p = &g_seqInstance[s & 0x7fffffff];
        p->pendingFade.trackMute2[0] = mask0;
        p->pendingFade.trackMute2[1] = mask1;
        p->pendingFade.flags |= SND_CROSSFADE_TRACKMUTE;
    }
}
RE_HOOK(0x004F7D20, seqMute);

void __fastcall sndSeqMute(u32 seqId, u32 mask0, u32 mask1)
{
    LOCKED(seqMute(seqId, mask0, mask1));
}
RE_HOOK(0x004F7D80, sndSeqMute);

// Fades the default group of the sequence (end action SEQ_END_*) and every
// other track group to vol.
void __fastcall seqVolume(u8 vol, u16 timeMs, u32 seqId, u8 endAction)
{
    u32 s = seqGetPrivateId(seqId);
    if (s == 0xffffffff) return;
    if (!(s & 0x80000000)) {
        SEQ_INSTANCE* q = &g_seqInstance[s];
        synthVolume(vol, timeMs, q->defVolGroup, endAction, seqId);
        for (u32 t = 0; t < 0x40; t++)
            if (q->trackVolGroup[t] != q->defVolGroup) synthVolume(vol, timeMs, q->trackVolGroup[t], 0, 0);
    } else {
        SEQ_INSTANCE* p = &g_seqInstance[s & 0x7fffffff];
        switch (endAction & 0xf) {
        case SEQ_END_NONE:
            p->pendingFade.volume2 = vol;
            break;
        case SEQ_END_STOP:
            p->pendingFadeResult = 0;
            break;
        case SEQ_END_PAUSE:
            p->pendingFade.volume2 = vol;
            p->pendingFade.flags |= SND_CROSSFADE_PAUSE2;
            break;
        case SEQ_END_MUTE:
            p->pendingFade.volume2 = vol;
            p->pendingFade.flags |= SND_CROSSFADE_MUTE2;
            break;
        }
    }
}
RE_HOOK(0x004F7DB0, seqVolume);

void __fastcall sndSeqVolume(u8 vol, u16 timeMs, u32 seqId, u8 endAction)
{
    LOCKED(seqVolume(vol, timeMs, seqId, endAction));
}
RE_HOOK(0x004F7EC0, sndSeqVolume);

// Fades out the first song (stop, pause or mute) and starts or continues the second with a fade in.
// Flag 4 defers everything to the next controller 104 event of the first song (kept in its
// pendingFade). unlocked is set when the sequencer calls this itself, with the lock already held.
void __fastcall seqCrossFade(SND_CROSSFADE* cf, u32* newSeqId, u8 unlocked)
{
    u32 s = seqGetPrivateId(cf->seqId1);
    if (s == 0xffffffff) return;
    if (cf->flags & SND_CROSSFADE_WAIT) {
        SEQ_INSTANCE* q = &g_seqInstance[s];
        q->pendingFade = *cf;
        q->pendingFadeActive = 1;
        q->pendingFadeResult = newSeqId;
        q->pendingFade.flags &= (u8)~SND_CROSSFADE_WAIT;
        *newSeqId = cf->seqId1 | 0x80000000;
        return;
    }
    u8 endAct = (cf->flags & SND_CROSSFADE_PAUSE1) ? SEQ_END_PAUSE
              : ((cf->flags & SND_CROSSFADE_MUTE1) ? SEQ_END_MUTE : SEQ_END_STOP);
    if (unlocked) seqVolume(0, cf->time1, cf->seqId1, endAct);
    else sndSeqVolume(0, cf->time1, cf->seqId1, endAct);
    if (!newSeqId) return;
    if (cf->flags & SND_CROSSFADE_CONTINUE2) {
        if (seqGetPrivateId(cf->seqId2) == 0xffffffff) {
            *newSeqId = 0xffffffff;
            return;
        }
        if (unlocked) {
            seqContinue(cf->seqId2);
            seqVolume(cf->volume2, cf->time2, cf->seqId2, 0);
            if (cf->flags & SND_CROSSFADE_TRACKMUTE) seqMute(cf->seqId2, cf->trackMute2[0], cf->trackMute2[1]);
            if (cf->flags & SND_CROSSFADE_SPEED) seqSpeed(cf->seqId2, cf->speed2);
        } else {
            sndSeqContinue(cf->seqId2);
            sndSeqVolume(cf->volume2, cf->time2, cf->seqId2, 0);
            if (cf->flags & SND_CROSSFADE_TRACKMUTE) sndSeqMute(cf->seqId2, cf->trackMute2[0], cf->trackMute2[1]);
            if (cf->flags & SND_CROSSFADE_SPEED) sndSeqSpeed(cf->seqId2, cf->speed2);
        }
        *newSeqId = cf->seqId2;
        return;
    }

    SND_PLAYPARA para;
    para.flags = SND_PLAYPARA_VOLUME;
    if (cf->flags & SND_CROSSFADE_PAUSE2) para.flags = SND_PLAYPARA_VOLUME | SND_PLAYPARA_PAUSE;
    if (cf->flags & SND_CROSSFADE_SPEED) {
        para.flags |= SND_PLAYPARA_SPEED;
        para.speed = cf->speed2;
    }
    if (cf->flags & SND_CROSSFADE_TRACKMUTE) {
        para.flags |= SND_PLAYPARA_TRACKMUTE;
        para.trackMute[0] = cf->trackMute2[0];
        para.trackMute[1] = cf->trackMute2[1];
    }
    para.volTime = cf->time2;
    para.volume = cf->volume2;
    para.numVolGroups = 0;
    if (unlocked) {
        *newSeqId = sndSeqPlayEx(cf->groupId2, cf->songId2, cf->songData2, &para, 1, cf->studio2);
        if (*newSeqId != 0xffffffff && (cf->flags & SND_CROSSFADE_MUTE2)) seqMute(*newSeqId, 0, 0);
    } else {
        *newSeqId = sndSeqPlay(cf->groupId2, cf->songId2, cf->songData2, &para, cf->studio2);
        if (*newSeqId != 0xffffffff && (cf->flags & SND_CROSSFADE_MUTE2)) sndSeqMute(*newSeqId, 0, 0);
    }
}
RE_HOOK(0x004F7F70, seqCrossFade);

void __fastcall sndSeqCrossFade(SND_CROSSFADE* cf, u32* newSeqId)
{
    LOCKED(seqCrossFade(cf, newSeqId, 0));
}
RE_HOOK(0x004F81F0, sndSeqCrossFade);

// True if the id is -1 or no longer a pending (bit 31) id.
u8 __fastcall sndSeqCrossFadeDone(const u32* seqId)
{
    if (*seqId == 0xffffffff) return 1;
    return (u8)(~*seqId >> 31);
}
RE_HOOK(0x004F8220, sndSeqCrossFadeDone);

// ---------------------------------------------------------------- note lists (slot g_seqCur)

// Takes a note from the free list and links it into the active list.
SEQ_NOTE* __cdecl seqNoteAlloc(void)
{
    SEQ_NOTE* n = g_seqNoteFreeList;
    if (n) {
        g_seqNoteFreeList = n->next;
        if (g_seqNoteFreeList) g_seqNoteFreeList->prev = 0;
        n->prev = 0;
        n->next = g_seqCur->activeNotes;
        if (n->next) g_seqCur->activeNotes->prev = n;
        g_seqCur->activeNotes = n;
    }
    return n;
}
RE_HOOK(0x004F8660, seqNoteAlloc);

// Unlinks a note from the active list and pushes it on the free list.
void __fastcall seqNoteFree(SEQ_NOTE* note)
{
    if (note->next) note->next->prev = note->prev;
    if (note->prev) note->prev->next = note->next;
    else g_seqCur->activeNotes = note->next;
    note->next = g_seqNoteFreeList;
    if (g_seqNoteFreeList) g_seqNoteFreeList->prev = note;
    note->prev = 0;
    g_seqNoteFreeList = note;
}
RE_HOOK(0x004F86B0, seqNoteFree);

// The same for the released list.
void __fastcall seqNoteReleasedToFree(SEQ_NOTE* note)
{
    if (note->next) note->next->prev = note->prev;
    if (note->prev) note->prev->next = note->next;
    else g_seqCur->releasedNotes = note->next;
    note->next = g_seqNoteFreeList;
    if (g_seqNoteFreeList) g_seqNoteFreeList->prev = note;
    note->prev = 0;
    g_seqNoteFreeList = note;
}
RE_HOOK(0x004F8320, seqNoteReleasedToFree);

// Moves a note from the active to the released list.
void __fastcall seqNoteActiveToReleased(SEQ_NOTE* note)
{
    if (note->next) note->next->prev = note->prev;
    if (note->prev) note->prev->next = note->next;
    else g_seqCur->activeNotes = note->next;
    note->next = g_seqCur->releasedNotes;
    if (note->next) g_seqCur->releasedNotes->prev = note;
    note->prev = 0;
    g_seqCur->releasedNotes = note;
}
RE_HOOK(0x004F8810, seqNoteActiveToReleased);

// Released notes whose voice is gone go back to the pool.
void __cdecl seqFreeReleasedNotes(void)
{
    SEQ_NOTE* n = g_seqCur->releasedNotes;
    while (n) {
        SEQ_NOTE* next = n->next;
        if (sndFXCheck(n->vid) == 0xffffffff) seqNoteReleasedToFree(n);
        n = next;
    }
}
RE_HOOK(0x004F82F0, seqFreeReleasedNotes);

// Controllers 0x82 and 7 on the current slot's channel set.
void __fastcall seqSendCtrl82(u8 value, u8 channel)
{
    inpSetMidiCtrl(0x82, channel, (u8)g_seqCurSlot, value);
}
RE_HOOK(0x004F8700, seqSendCtrl82);

void __fastcall seqSetChannelVolume(u8 value, u8 channel)
{
    inpSetMidiCtrl(MIDI_CTRL_VOLUME, channel, (u8)g_seqCurSlot, value);
}
RE_HOOK(0x004F8DA0, seqSetChannelVolume);

// ---------------------------------------------------------------- per-block handlers

static inline u8 Clamp7(s32 v)
{
    return v > 0x7f ? 0x7f : (u8)(v < 0 ? 0 : v);
}

// Plays the due events of the 64 patterns. Returns nonzero while any pattern is running.
u8 __cdecl seqHandlePatterns(void)
{
    u8 active = 0;
    for (s32 t = 0; t < 0x40; t++) {
        SEQ_PATTERN_STATE* p = &g_seqCur->pattern[t];
        if (p->event) active = 1;
        while (p->event) {
            u32 time = ((SNG_EVENT*)p->event)->delta + p->eventTick;
            if (time > p->tick + g_seqCur->tickLookahead) break;
            p->eventTick = time;
            SNG_EVENT* e = (SNG_EVENT*)p->event;
            u8 midi = p->channel;
            u8 key = e->key, vel = e->velocity;
            if (key == 0xff && vel == 0xff) {
                p->event = 0;
                continue;
            }
            u32 size = 4;
            if ((key & 0x80) && vel == 0) {
                seqSetProgram(g_seqCur, key & 0x7f, midi);
            } else if ((key & 0x80) && vel == 1) {
                seqSendCtrl82(key & 0x7f, midi);
            } else if ((key & 0x80) && (vel & 0x80)) {
                if ((vel & 0x7f) == 0x68) {     // sync point of a deferred crossfade
                    if (g_seqCur->pendingFadeActive) {
                        seqCrossFade(&g_seqCur->pendingFade, g_seqCur->pendingFadeResult, 1);
                        g_seqCur->pendingFadeActive = 0;
                    }
                } else {
                    inpSetMidiCtrl(vel & 0x7f, midi, (u8)g_seqCurSlot, key & 0x7f);
                }
            } else if (key || vel) {
                size = 6;
                u8 track = p->track;
                if (g_seqCur->trackEnable[track >> 5] & (1u << (track & 0x1f))) {
                    u32 prog = g_seqCur->chanProgram[midi];
                    if (prog != 0xffffffff) {
                        u8 k = Clamp7(key + p->transpose);
                        u8 v = Clamp7(vel + p->velocityAdd);
                        SEQ_NOTE* note = seqNoteAlloc();
                        if (note) {
                            u32 vid = synthStartSound(prog, k, v, 0x40, midi, (u8)g_seqCurSlot, 0, track,
                                                      g_seqCur->trackVolGroup[track],
                                                      g_seqCurFadingOut ? -1 : 0, 0);
                            if (vid != 0xffffffff) {
                                note->vid = vid;
                                note->endTick = ((SNG_EVENT*)p->event)->duration + time;
                                note->frac = p->frac;
                                note->tick = p->tick;
                            } else {
                                seqNoteFree(note);
                            }
                        }
                    }
                }
            }
            p->event += size;
        }
    }
    return active;
}
RE_HOOK(0x004F8370, seqHandlePatterns);

// Adds the tick step to the clocks of the patterns that have something left to play.
void __cdecl seqAdvancePatternClocks(void)
{
    for (s32 i = 0; i < 0x40; i++) {
        SEQ_PATTERN_STATE* p = &g_seqCur->pattern[i];
        if (!p->event && !p->pitchStream && !p->modStream) continue;
        u32 f = p->frac + g_seqCur->tickStepFrac;
        p->frac = f & 0xffff;
        p->tick += ((s32)f >> 16) + g_seqCur->tickStepInt;
    }
}
RE_HOOK(0x004F8710, seqAdvancePatternClocks);

// Advances the note clocks; a note whose time is up gets a key-off and moves to the released list.
// Returns nonzero if there were active notes.
u8 __cdecl seqHandleNoteOffs(void)
{
    SEQ_NOTE* n = g_seqCur->activeNotes;
    if (!n) return 0;
    while (n) {
        SEQ_NOTE* next = n->next;
        if ((s32)(n->tick + g_seqCur->tickLookahead) < (s32)n->endTick) {
            u32 f = n->frac + g_seqCur->tickStepFrac;
            n->frac = f & 0xffff;
            n->tick += ((s32)f >> 16) + g_seqCur->tickStepInt;
        } else {
            synthFXKeyOff(n->vid);
            seqNoteActiveToReleased(n);
        }
        n = next;
    }
    return 1;
}
RE_HOOK(0x004F8790, seqHandleNoteOffs);

// The pitch and mod wheel streams are delta coded: a time (1 byte, or 2 with bit 7) and a value
// change (7 or 15 bit signed); 0x80 0x00 ends a stream.
void __cdecl seqHandlePitchWheel(void)
{
    for (s32 t = 0; t < 0x40; t++) {
        SEQ_PATTERN_STATE* p = &g_seqCur->pattern[t];
        while (p->pitchStream) {
            u8 b1 = p->pitchStream[0], b2 = p->pitchStream[1];
            if (b1 == 0x80 && b2 == 0) {
                p->pitchStream = 0;
                break;
            }
            u16 dt;
            s32 len;
            if (b1 & 0x80) {
                dt = (u16)((b1 & 0x7f) << 8 | b2);
                len = 2;
            } else {
                dt = b1;
                len = 1;
            }
            u32 nt = p->pitchTick + dt;
            if (p->tick + g_seqCur->tickLookahead < nt) break;
            p->pitchStream += len;
            p->pitchTick = nt;
            b1 = p->pitchStream[0];
            s16 delta;
            if (b1 & 0x80) {
                delta = (s16)((s16)(((b1 & 0x7f) << 8 | p->pitchStream[1]) << 1) >> 1);
                p->pitchStream += 2;
            } else {
                delta = (s16)((s16)((s16)(s8)b1 << 9) >> 9);
                p->pitchStream += 1;
            }
            p->pitchValue = (u16)(p->pitchValue + delta);
            inpSetMidiCtrl(MIDI_CTRL_PITCHBEND, p->channel, (u8)g_seqCurSlot, (u8)(p->pitchValue >> 7));
            inpSetMidiCtrl(MIDI_CTRL_PITCHBEND + 1, p->channel, (u8)g_seqCurSlot, p->pitchValue & 0x7f);
        }
    }
}
RE_HOOK(0x004F8880, seqHandlePitchWheel);

// Quirk: unlike the pitch wheel, the time is taken as signed and a 1-byte value is not sign-extended
// from 7 bits.
void __cdecl seqHandleModWheel(void)
{
    for (s32 t = 0; t < 0x40; t++) {
        SEQ_PATTERN_STATE* p = &g_seqCur->pattern[t];
        while (p->modStream) {
            u8 b1 = p->modStream[0], b2 = p->modStream[1];
            if (b1 == 0x80 && b2 == 0) {
                p->modStream = 0;
                break;
            }
            u16 dt;
            s32 len;
            if (b1 & 0x80) {
                dt = (u16)((b1 & 0x7f) << 8 | b2);
                len = 2;
            } else {
                dt = b1;
                len = 1;
            }
            u32 nt = p->modTick + (s16)dt;
            if (p->tick + g_seqCur->tickLookahead < nt) break;
            p->modStream += len;
            p->modTick = nt;
            b1 = p->modStream[0];
            s16 delta;
            if (b1 & 0x80) {
                delta = (s16)((s16)(((b1 & 0x7f) << 8 | p->modStream[1]) << 1) >> 1);
                p->modStream += 2;
            } else {
                delta = (s8)b1;
                p->modStream += 1;
            }
            p->modValue = (u16)(p->modValue + delta);
            inpSetMidiCtrl(MIDI_CTRL_MODULATION, p->channel, (u8)g_seqCurSlot, (u8)(p->modValue >> 7));
            inpSetMidiCtrl(MIDI_CTRL_MODULATION + 0x20, p->channel, (u8)g_seqCurSlot, p->modValue & 0x7f);
        }
    }
}
RE_HOOK(0x004F89B0, seqHandleModWheel);

// Ticks per mixed block (16.16) from the tempo (384 ticks per beat), the block length and the speed.
void __cdecl seqCalcTickStep(void)
{
    u32 blockSec = (u32)((s32)(g_salChunkInit << 16) / (s32)g_synthOutputRate);
    u32 step = ((g_seqCur->bpm * 0xc00) / 60 * blockSec >> 3) * g_seqCur->speed >> 8;
    g_seqCur->tickStepFrac = step & 0xffff;
    g_seqCur->tickStepInt = step >> 16;
    g_seqCur->tickLookahead = (s32)g_seqCur->tickStepInt >> 1;
}
RE_HOOK(0x004F8DB0, seqCalcTickStep);

// Applies the tempo entries that are due.
void __cdecl seqHandleTempo(void)
{
    if (!g_seqCur->tempoTable) return;
    while (g_seqCur->tempoCur->tick != 0xffffffff) {
        if (g_seqCur->tempoCur->tick > g_seqCur->tempoTick + g_seqCur->tickLookahead) break;
        g_seqCur->bpm = g_seqCur->tempoCur->bpm;
        synthSetBpm(g_seqCur->bpm, (u8)g_seqCurSlot);
        g_seqCur->tempoCur++;
    }
}
RE_HOOK(0x004F8E30, seqHandleTempo);

void __cdecl seqAdvanceTempoClock(void)
{
    if (!g_seqCur->tempoTable) return;
    u32 f = g_seqCur->tempoFrac + g_seqCur->tickStepFrac;
    g_seqCur->tempoFrac = f & 0xffff;
    g_seqCur->tempoTick += (f >> 16) + g_seqCur->tickStepInt;
}
RE_HOOK(0x004F8EB0, seqAdvanceTempoClock);

// On a song loop: rewinds the tempo table.
void __fastcall seqRestartTempo(u32 time)
{
    if (!g_seqCur->tempoTable) return;
    g_seqCur->tempoCur = g_seqCur->tempoTable;
    g_seqCur->tempoTick = time;
    g_seqCur->tempoFrac = 0;
    seqHandleTempo();
    seqCalcTickStep();
}
RE_HOOK(0x004F8F00, seqRestartTempo);

// Walks the track entries: starts a pattern, loops (0xFFFE) or ends (0xFFFF). Returns nonzero while
// any track is running.
u8 __cdecl seqHandleTracks(void)
{
    u8 firstLoop = 1;
    u8 active = 0;
    for (s32 t = 0; t < 0x40; t++) {
        SEQ_TRACK_STATE* tr = &g_seqCur->track[t];
        if (!tr->cur) continue;
        active = 1;
        u8 ended = 0;
        while (tr->cur->tick <= tr->tick + g_seqCur->tickLookahead) {
            SNG_TRACK_ENTRY* e = tr->cur;
            if (e->pattern == 0xfffe) {
                if (g_seqCur->noLoop) {
                    tr->cur = 0;
                    ended = 1;
                    break;
                }
                tr->cur = tr->base + (u16)((u8)e->transpose | (u8)e->velocityAdd << 8);
                tr->tick = g_seqCur->song->loopStartTick;
                tr->frac = 0;
                if (firstLoop) {
                    seqRestartTempo(g_seqCur->song->loopStartTick);
                    firstLoop = 0;
                    g_seqCur->loopCount++;
                }
            } else if (e->pattern == 0xffff) {
                tr->cur = 0;
                ended = 1;
                break;
            } else {
                u8* song = (u8*)g_seqCur->song;
                u8* pattern = song + ((u32*)(song + g_seqCur->song->patternTableOff))[e->pattern];
                SEQ_PATTERN_STATE* p = &g_seqCur->pattern[t];
                p->tick = 0;
                p->frac = 0;
                p->event = pattern + sizeof(SNG_PATTERN_HEADER);
                p->eventTick = 0;
                u32 pw = ((SNG_PATTERN_HEADER*)pattern)->pitchWheelOff;
                p->pitchStream = pw ? song + pw : 0;
                p->pitchTick = 0;
                p->pitchValue = 0x2000;
                u32 mw = ((SNG_PATTERN_HEADER*)pattern)->modWheelOff;
                p->modStream = mw ? song + mw : 0;
                p->modTick = 0;
                p->modValue = 0;
                p->channel = song[g_seqCur->song->channelMapOff + t];
                p->velocityAdd = e->velocityAdd;
                p->transpose = e->transpose;
                p->track = (u8)t;
                if (e->program != 0xff) seqSetProgram(g_seqCur, e->program, p->channel);
                if (e->volume != 0xff) seqSetChannelVolume(e->volume, p->channel);
                tr->cur++;
            }
        }
        if (ended) continue;
        u32 f = tr->frac + g_seqCur->tickStepFrac;
        tr->frac = f & 0xffff;
        tr->tick += (f >> 16) + g_seqCur->tickStepInt;
    }
    return active;
}
RE_HOOK(0x004F8B00, seqHandleTracks);

// Per-block driver of the 8 slots; frees a slot when everything in it has ended.
void __cdecl seqHandle(void)
{
    if (g_salChunkInit == 0) return;
    for (u32 i = 0; i < 8; i++) {
        if (!g_seqInstance[i].playing) continue;
        g_seqCur = &g_seqInstance[i];
        g_seqCurSlot = i;
        g_seqCurFadingOut = synthIsFadeOutActive(g_seqInstance[i].defVolGroup);
        seqHandleTempo();
        seqCalcTickStep();
        seqAdvanceTempoClock();
        u8 tracks = seqHandleTracks();
        u8 patterns = seqHandlePatterns();
        seqHandlePitchWheel();
        seqHandleModWheel();
        seqAdvancePatternClocks();
        u8 notes = seqHandleNoteOffs();
        seqFreeReleasedNotes();
        if (!tracks && !patterns && !notes) {
            g_seqInstance[i].playing = 0;
            g_seqInstance[i].isFree = 1;
        }
    }
}
RE_HOOK(0x004F8230, seqHandle);

// Links the 256 notes of the pool into the free list.
void __cdecl seqInitNotePool(void)
{
    SEQ_NOTE* prev = 0;
    g_seqNoteFreeList = g_seqNotePool;
    for (s32 i = 0; i < 0x100; i++) {
        g_seqNotePool[i].prev = prev;
        if (prev) prev->next = &g_seqNotePool[i];
        prev = &g_seqNotePool[i];
    }
    prev->next = 0;
}
RE_HOOK(0x004F8F70, seqInitNotePool);

void __cdecl seqResetIds(void)
{
    g_seqNextId = 0;
}
RE_HOOK(0x004F8FA0, seqResetIds);

void __cdecl seqInit(void)
{
    for (u32 i = 0; i < 8; i++) {
        g_seqInstance[i].playing = 0;
        g_seqInstance[i].isFree = 1;
    }
    seqInitNotePool();
    seqResetIds();
}
RE_HOOK(0x004F8F40, seqInit);

// ---------------------------------------------------------------- starting songs

// map[program] = index of the page entry for that program, 0xFF = none.
void __fastcall seqBuildPageMap(u8* map, const MUSYX_PAGE_ENTRY* page)
{
    for (u32 i = 0; i < 0x80; i++) map[i] = 0xff;
    u8 idx = 0;
    for (; page->program != 0xff; page++) map[page->program] = idx++;
}
RE_HOOK(0x004F78E0, seqBuildPageMap);

// Gives a slot the next free 31-bit sequence id.
u32 __fastcall seqAllocId(u32 slot)
{
    u32 id;
    do {
        u32 i;
        do {
            id = g_seqNextId;
            g_seqNextId = (id + 1) & 0x7fffffff;
            for (i = 0; i < 8; i++)
                if (g_seqInstance[i].isFree == 0 && g_seqInstance[i].seqId == id) break;
        } while (i < 8);
    } while (id == 0xffffffff);
    g_seqInstance[slot].seqId = id;
    return id;
}
RE_HOOK(0x004F77D0, seqAllocId);

// Channel program (the drum page on channel 9) as object id << 16 | priority << 8 | max voices.
void __fastcall seqSetProgram(SEQ_INSTANCE* seq, u8 prog, u8 channel)
{
    if (channel == 9) {
        u8 i = seq->drumMap[prog];
        if (i != 0xff)
            seq->chanProgram[9] = (u32)seq->drumPage[i].objectId << 16 | (u32)seq->drumPage[i].priority << 8 |
                                  seq->drumPage[i].maxVoices;
    } else {
        u8 i = seq->normMap[prog];
        if (i != 0xff)
            seq->chanProgram[channel] = (u32)seq->normPage[i].objectId << 16 |
                                        (u32)seq->normPage[i].priority << 8 | seq->normPage[i].maxVoices;
    }
}
RE_HOOK(0x004F7820, seqSetProgram);

// Takes a free slot, builds the program maps, applies the play parameters, resets the tracks and
// the tempo, then applies the MIDI setup. Returns the new seq id, or -1 when all slots are in use.
u32 __fastcall seqStartPlay(MUSYX_PAGE_ENTRY* normPage, MUSYX_PAGE_ENTRY* drumPage, MUSYX_MIDISETUP* setup,
                            SNG_HEADER* song, SND_PLAYPARA* para, u8 studio)
{
    u32 slot;
    for (slot = 0; slot < 8; slot++)
        if (g_seqInstance[slot].isFree) break;
    if (slot == 8) return 0xffffffff;
    SEQ_INSTANCE* s = &g_seqInstance[slot];
    s->pendingFadeActive = 0;
    s->normPage = normPage;
    s->drumPage = drumPage;
    s->song = song;
    seqBuildPageMap(s->normMap, s->normPage);
    seqBuildPageMap(s->drumMap, s->drumPage);
    u8 set = (u8)slot;
    s->defVolGroup = set + 0x17;
    for (s32 i = 0; i < 0x40; i++) s->trackVolGroup[i] = s->defVolGroup;
    s->studio = studio;
    if (!para) {
        s->speed = 0x100;
        s->trackEnable[0] = 0xffffffff;
        s->trackEnable[1] = 0xffffffff;
    } else {
        if (para->flags & SND_PLAYPARA_TRACKMUTE) {
            s->trackEnable[0] = para->trackMute[0];
            s->trackEnable[1] = para->trackMute[1];
        } else {
            s->trackEnable[0] = 0xffffffff;
            s->trackEnable[1] = 0xffffffff;
        }
        s->speed = (para->flags & SND_PLAYPARA_SPEED) ? para->speed : 0x100;
        if (para->flags & SND_PLAYPARA_GROUPS) {
            for (s32 i = 0; i < para->numTrackGroups; i++) {
                s->trackVolGroup[para->trackGroups[i * 2]] = para->trackGroups[i * 2 + 1];
                synthSetVolGroupType(para->trackGroups[i * 2 + 1], 0);
            }
        }
        if (para->flags & SND_PLAYPARA_VOLUME) {
            // Each group is set to silence first, then faded to the volume.
            synthVolume(0, 0, s->defVolGroup, 0, 0);
            synthVolume(para->volume, para->volTime, s->defVolGroup, 0, 0);
            for (s32 i = 0; i < para->numVolGroups; i++) {
                synthVolume(0, 0, para->volGroups[i], 0, 0);
                synthVolume(para->volume, para->volTime, para->volGroups[i], 0, 0);
            }
        }
    }
    s->bpm = song->initialTempo;
    synthSetBpm(s->bpm, set);
    if (song->tempoTableOff) {
        s->tempoFrac = 0;
        s->tempoTable = (SNG_TEMPO_ENTRY*)((u8*)song + song->tempoTableOff);
        s->tempoCur = s->tempoTable;
        s->tempoTick = 0;
    } else {
        s->tempoTable = 0;
    }
    s->noLoop = 0;
    u32* trackTable = (u32*)((u8*)song + song->trackTableOff);
    for (s32 i = 0; i < 0x40; i++) {
        g_synthTrackVolume[i] = 0x7f;
        s->track[i].frac = 0;
        s->track[i].tick = 0;
        s->pattern[i].event = 0;
        s->pattern[i].pitchStream = 0;
        s->pattern[i].modStream = 0;
        if (trackTable[i]) {
            s->track[i].base = (SNG_TRACK_ENTRY*)((u8*)song + trackTable[i]);
            s->track[i].cur = (SNG_TRACK_ENTRY*)((u8*)song + trackTable[i]);
        } else {
            s->track[i].base = 0;
            s->track[i].cur = 0;
        }
    }
    s->activeNotes = 0;
    s->releasedNotes = 0;
    for (s32 i = 0; i < 0x10; i++) inpResetMidiCtrl((u8)i, set);
    for (s32 i = 0; i < 0x10; i++) s->chanProgram[i] = 0xffffffff;
    if (setup) {
        for (s32 i = 0; i < 0x10; i++) {
            seqSetProgram(s, setup->channel[i].program, (u8)i);
            inpSetMidiCtrl(MIDI_CTRL_VOLUME, (u8)i, set, setup->channel[i].volume);
            inpSetMidiCtrl(MIDI_CTRL_PAN, (u8)i, set, setup->channel[i].panning);
            inpSetMidiCtrl(MIDI_CTRL_REVERB, (u8)i, set, setup->channel[i].reverb);
            inpSetMidiCtrl(MIDI_CTRL_CHORUS, (u8)i, set, setup->channel[i].chorus);
        }
    }
    s->loopCount = 0;
    if (!para || !(para->flags & SND_PLAYPARA_PAUSE)) s->playing = 1;
    u32 id = seqAllocId(slot);
    s->isFree = 0;
    return id;
}
RE_HOOK(0x004F7490, seqStartPlay);

// Finds the song group sgid among the pushed groups and the MIDI setup of song sid in it, and starts
// the song. Locks the mixer unless irqCall.
u32 __fastcall sndSeqPlayEx(u16 sgid, u16 sid, void* arrfile, SND_PLAYPARA* para, u8 irqCall, u8 studio)
{
    if (g_sndActive) {
        for (s32 i = 0; i < g_groupStackDepth; i++) {
            if (g_groupStack[i].group->groupId != sgid) continue;
            MUSYX_GROUP_HEADER* g = g_groupStack[i].group;
            if (g->type != 0) break;
            u8* base = g_groupStack[i].base;
            MUSYX_PAGE_ENTRY* norm = (MUSYX_PAGE_ENTRY*)(base + g->pageOrFxOff);
            MUSYX_PAGE_ENTRY* drum = (MUSYX_PAGE_ENTRY*)(base + g->drumPageOff);
            for (MUSYX_MIDISETUP* m = (MUSYX_MIDISETUP*)(base + g->midiSetupOff); m->songId != 0xffff; m++) {
                if (m->songId != sid) continue;
                if (irqCall) return seqStartPlay(norm, drum, m, (SNG_HEADER*)arrfile, para, studio);
                hwDisableIrq();
                u32 r = seqStartPlay(norm, drum, m, (SNG_HEADER*)arrfile, para, studio);
                hwEnableIrq();
                return r;
            }
            break;
        }
    }
    return 0xffffffff;
}
RE_HOOK(0x004F5F90, sndSeqPlayEx);

u32 __fastcall sndSeqPlay(u16 sgid, u16 sid, void* arrfile, SND_PLAYPARA* para, u8 studio)
{
    return sndSeqPlayEx(sgid, sid, arrfile, para, 0, studio);
}
RE_HOOK(0x004F6070, sndSeqPlay);
