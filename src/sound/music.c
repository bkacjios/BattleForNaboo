// The music's state machine over three channels: the mission's song, the one queued over it (combat) and a jingle
// (0x455EB0-0x456D30).
#include "sound/sound.h"

#include "gsys/gsys.h"
#include "world/l3d.h"

#define g_LowMemory         RE_GLOBAL(0x00543418, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
RE_VAR(0x0054C4B8, LevelFile*, g_Level);
#define g_LevelReverb       RE_IMAGE(0x00527820, u32)       // SAL_REVERB* by level, in the original's data
#define g_MusicFlags        RE_GLOBAL(0x00549318, u32)
#define g_Music             RE_ARRAY(0x0054931C, MusicChannel)          // [3]: main, queued, jingle

// g_MusicFlags; the channels' flags use the same bits
#define MUSIC_MAIN          0x00000001
#define MUSIC_QUEUED        0x00000002
#define MUSIC_JINGLE        0x00000004
#define MUSIC_JINGLE_PAUSES 0x00000010
#define MUSIC_WANT_QUEUED   0x00000100
#define MUSIC_WANT_JINGLE   0x00000200
#define MUSIC_WANT_STOP     0x00000400    // fade the queued song out
#define MUSIC_WANT_MAIN     0x00000800
#define MUSIC_WANT_REQUEUE  0x00001000
#define MUSIC_END_JINGLE    0x00002000
#define MUSIC_FADE_QUEUED   0x00010000    // what the running fade ends in
#define MUSIC_FADE_JINGLE   0x00020000
#define MUSIC_FADE_MAIN     0x00040000
#define MUSIC_STARTED       0x01000000
#define MUSIC_FADING        0x04000000
#define MUSIC_CROSSFADING   0x08000000

#define NO_SONG 0xffff
#define NO_SEQ  0xffffffff

static s32 Music_Ms(f32 seconds)
{
    return (s32)((long double)seconds * 1000.0f);
}

// Loads the level's songs, silences the channels and sets the level's reverb.
void __cdecl Music_StartLevel(void)
{
    if (!(g_LoopFlags & 0x10000)) {
        const u16* song = Level_Songs();
        if (song != NULL) {
            for (; *song != NO_SONG; song++) {
                if (*song >= 1) {
                    Sound_LoadSongGroup((u16)(*song - 1));
                    Audio_LoadSong((u16)(*song - 1));
                }
            }
        }
    } else {
        u32 song = g_StartLevel == 0x15 ? 0x44 : 0x43;
        Sound_LoadSongGroup((u16)song);
        Audio_LoadSong(song);
    }
    g_MusicFlags = 0;
    __builtin_memset(g_Music, 0, 3 * sizeof(MusicChannel));
    for (s32 i = 0; i < 3; i++) {
        g_Music[i].fadeSeqId = NO_SEQ;
        g_Music[i].seqId = NO_SEQ;
        g_Music[i].song = NO_SONG;
    }
    u32 word = g_LevelReverb[g_StartLevel];
    const SAL_REVERB* reverb = word != 0 ? RE_IMAGE_PTR(word) : NULL;
    if (reverb != NULL && !g_LowMemory)
        sndSetReverb(0, reverb);
}
RE_HOOK(0x00455EB0, Music_StartLevel);

void __cdecl Music_Nop(void)
{
}
RE_HOOK(0x00455FE0, Music_Nop);

// Stops a channel at once; what was wanted of it becomes a new start.
void __fastcall Music_Stop(u32 channel)
{
    u32 bit = channel == 0 ? MUSIC_MAIN : channel == 1 ? MUSIC_QUEUED : 0;
    MusicChannel* c = &g_Music[channel];
    if (sndSeqCheck(c->seqId)) {
        sndSeqStop(c->seqId);
        c->seqId = NO_SEQ;
        c->song = NO_SONG;
    }
    g_MusicFlags &= ~bit;
    c->flags &= ~(bit | 0x0f000000);
    if (channel == 0) {
        if (g_MusicFlags & MUSIC_WANT_MAIN)
            g_MusicFlags = (g_MusicFlags & ~MUSIC_WANT_MAIN) | MUSIC_WANT_STOP;
    } else if (channel == 1) {
        if (g_MusicFlags & MUSIC_WANT_REQUEUE)
            g_MusicFlags = (g_MusicFlags & ~MUSIC_WANT_REQUEUE) | MUSIC_WANT_QUEUED;
    }
}
RE_HOOK(0x00456900, Music_Stop);

// Continues a paused song, or starts the channel's song again.
void __fastcall Music_Resume(MusicChannel* channel)
{
    if (sndSeqCheck(channel->seqId)) {
        sndSeqContinue(channel->seqId);
        sndSeqVolume(0x7f, Music_Ms(channel->fadeIn), channel->seqId, 0);
    } else {
        SND_PLAYPARA para = { 0 };
        para.flags = SND_PLAYPARA_VOLUME;
        para.volume = 0x7f;
        para.volTime = Music_Ms(channel->fadeIn);
        channel->seqId = Sound_SongPlay(channel->song, &para);
        channel->flags |= MUSIC_STARTED;
    }
}
RE_HOOK(0x004569E0, Music_Resume);

// Goes from one channel's song to another's: a crossfade, a fade out, or a start with a fade in. pause keeps the old
// song to be continued.
void __fastcall Music_Switch(MusicChannel* from, MusicChannel* to, u8 pause)
{
    if (to == NULL) {
        sndSeqVolume(0, Music_Ms(from->fadeOut), from->seqId, pause ? 2 : 1);
        from->flags |= MUSIC_FADING;
        g_MusicFlags |= MUSIC_FADING;
    } else if (from != NULL && sndSeqCheck(from->seqId)) {
        if (to->crossfade) {
            SND_CROSSFADE fade = { 0 };
            fade.seqId1 = from->seqId;
            fade.seqId2 = to->fadeSeqId;
            fade.time1 = Music_Ms(to->fadeOut);
            fade.time2 = Music_Ms(to->fadeIn);
            fade.songData2 = Sound_SongData(to->nextSong);
            fade.groupId2 = Sound_SongGroup(to->nextSong);
            fade.songId2 = to->nextSong;
            fade.volume2 = to->nextVolume;
            fade.flags = (sndSeqCheck(fade.seqId2) ? SND_CROSSFADE_CONTINUE2 : 0) | (pause ? SND_CROSSFADE_PAUSE1 : 0);
            to->flags |= MUSIC_FADING | MUSIC_CROSSFADING;
            g_MusicFlags |= MUSIC_FADING | MUSIC_CROSSFADING;
            sndSeqCrossFade(&fade, &to->fadeSeqId);
        } else {
            sndSeqVolume(0, Music_Ms(to->fadeOut), from->seqId, pause ? 2 : 1);
            to->flags |= MUSIC_FADING;
            g_MusicFlags |= MUSIC_FADING;
        }
    } else {
        SND_PLAYPARA para = { 0 };
        para.flags = SND_PLAYPARA_VOLUME;
        para.volume = to->nextVolume;
        para.volTime = Music_Ms(to->fadeIn);
        to->seqId = Sound_SongPlay(to->nextSong, &para);
        to->flags |= MUSIC_STARTED;
    }
}
RE_HOOK(0x004566B0, Music_Switch);

// Back from the queued song to nothing: the main song returns, or the queued one just fades.
void __cdecl Music_ResumeMain(void)
{
    MusicChannel* main = &g_Music[0];
    MusicChannel* queued = &g_Music[1];
    if (g_MusicFlags & MUSIC_JINGLE)
        return;
    if ((g_MusicFlags & MUSIC_MAIN) && sndSeqCheck(main->seqId)) {
        main->nextVolume = main->volume;
        main->fadeSeqId = main->seqId;
        main->nextSong = main->song;
        Music_Switch(queued, main, 0);
    } else {
        queued->fadeOut = main->fadeOut;
        Music_Switch(queued, NULL, 0);
    }
    g_MusicFlags = (g_MusicFlags & ~MUSIC_WANT_STOP) | MUSIC_FADE_MAIN;
}
RE_HOOK(0x00456430, Music_ResumeMain);

// The queued song takes over from the main one, or replaces the queued one.
void __cdecl Music_StartQueued(void)
{
    if (g_MusicFlags & (MUSIC_FADE_JINGLE | MUSIC_JINGLE))
        return;
    if (g_MusicFlags & MUSIC_WANT_QUEUED) {
        Music_Switch(&g_Music[0], &g_Music[1], 1);
        g_MusicFlags = (g_MusicFlags & ~MUSIC_WANT_QUEUED) | MUSIC_FADE_QUEUED | MUSIC_QUEUED;
    } else {
        Music_Switch(&g_Music[1], &g_Music[1], 0);
        g_MusicFlags &= ~MUSIC_WANT_REQUEUE;
    }
}
RE_HOOK(0x00456500, Music_StartQueued);

// Starts or changes the main song.
void __cdecl Music_StartPending(void)
{
    MusicChannel* main = &g_Music[0];
    if (g_MusicFlags & (MUSIC_FADE_JINGLE | MUSIC_FADE_QUEUED | MUSIC_QUEUED | MUSIC_JINGLE))
        return;
    g_MusicFlags &= ~MUSIC_WANT_MAIN;
    if ((g_MusicFlags & MUSIC_MAIN) && sndSeqCheck(main->seqId)) {
        Music_Switch(main, main, 0);
        return;
    }
    main->volume = main->nextVolume;
    main->song = main->nextSong;
    Music_Switch(NULL, main, 0);
    g_MusicFlags |= MUSIC_MAIN;
    main->flags |= MUSIC_STARTED;
}
RE_HOOK(0x00456580, Music_StartPending);

void __cdecl Music_StartJingle(void)
{
    g_MusicFlags &= ~MUSIC_WANT_JINGLE;
    u32 flags = g_MusicFlags;
    MusicChannel* current = &g_Music[flags & MUSIC_JINGLE ? 2 : flags & MUSIC_QUEUED ? 1 : 0];
    Music_Switch(current, &g_Music[2], flags & MUSIC_JINGLE ? 0 : (flags >> 4) & 1);
    g_MusicFlags |= MUSIC_JINGLE | (g_MusicFlags & MUSIC_FADING ? MUSIC_FADE_JINGLE : 0);
}
RE_HOOK(0x00456620, Music_StartJingle);

static void Music_Promote(MusicChannel* c)
{
    c->seqId = c->fadeSeqId;
    c->song = c->nextSong;
    c->volume = c->nextVolume;
    c->fadeSeqId = NO_SEQ;
}

// Ends a fade or notices a song's end, then starts what is wanted.
void __stdcall Music_Update(f32 dt)
{
    (void)dt;
    MusicChannel* main = &g_Music[0];
    MusicChannel* queued = &g_Music[1];
    MusicChannel* c = &g_Music[g_MusicFlags & MUSIC_JINGLE ? 2 : g_MusicFlags & MUSIC_QUEUED ? 1 : 0];
    if (g_MusicFlags & MUSIC_FADING) {
        u32 set = 0, clear = 0;
        if (g_MusicFlags & MUSIC_FADE_MAIN) {
            if (g_MusicFlags & MUSIC_CROSSFADING) {
                if (sndSeqCrossFadeDone(&main->seqId)) {
                    c->fadeSeqId = NO_SEQ;
                    c->seqId = NO_SEQ;
                    clear = MUSIC_CROSSFADING | MUSIC_FADING | MUSIC_FADE_MAIN | MUSIC_QUEUED | MUSIC_JINGLE;
                    main->flags &= 0xf3fbfff9;
                }
            } else if (!sndSeqCheck(c->seqId)) {
                c->fadeSeqId = NO_SEQ;
                c->seqId = NO_SEQ;
                // Quirk: the queued fade's bit is cleared, not this one's
                clear = MUSIC_STARTED | MUSIC_FADING | MUSIC_FADE_QUEUED | MUSIC_QUEUED | MUSIC_JINGLE;
                if (g_MusicFlags & MUSIC_MAIN) {
                    main->nextSong = main->song;
                    main->nextVolume = main->volume;
                    set = MUSIC_WANT_MAIN;
                }
                main->flags &= 0xfafefff9;
            }
        } else if (g_MusicFlags & MUSIC_FADE_QUEUED) {
            if (g_MusicFlags & MUSIC_CROSSFADING) {
                if (sndSeqCrossFadeDone(&c->fadeSeqId)) {
                    Music_Promote(c);
                    queued->flags &= 0xf3feffff;
                    clear = MUSIC_CROSSFADING | MUSIC_FADING | MUSIC_FADE_QUEUED;
                }
            } else if (!sndSeqCheck(c->seqId)) {
                clear = MUSIC_STARTED | MUSIC_FADING | MUSIC_FADE_QUEUED;
                set = g_MusicFlags & MUSIC_QUEUED ? MUSIC_WANT_REQUEUE : MUSIC_WANT_MAIN;
                queued->flags &= 0xfafeffff;
            }
        } else if (g_MusicFlags & MUSIC_FADE_JINGLE) {
            if ((g_MusicFlags & MUSIC_CROSSFADING) && sndSeqCrossFadeDone(&c->fadeSeqId)) {
                Music_Promote(c);
                g_Music[2].flags &= 0xf3fdffff;
                clear = MUSIC_CROSSFADING | MUSIC_FADING | MUSIC_FADE_JINGLE;
            }
        } else if (g_MusicFlags & MUSIC_CROSSFADING) {
            if (sndSeqCrossFadeDone(&c->fadeSeqId)) {
                Music_Promote(c);
                clear = MUSIC_CROSSFADING | MUSIC_FADING;
            }
        } else if (!sndSeqCheck(c->seqId)) {
            clear = MUSIC_STARTED | MUSIC_FADING;
            set = g_MusicFlags & MUSIC_QUEUED ? MUSIC_WANT_REQUEUE : MUSIC_WANT_MAIN;
        }
        g_MusicFlags = (g_MusicFlags & ~clear) | set;
        c->flags = (c->flags & ~clear) | set;
    } else if (g_MusicFlags & MUSIC_JINGLE) {
        if (!sndSeqCheck(c->seqId)) {
            if (g_MusicFlags & MUSIC_JINGLE_PAUSES) {
                if ((g_MusicFlags & (MUSIC_WANT_STOP | MUSIC_WANT_REQUEUE)) && (g_MusicFlags & MUSIC_QUEUED)) {
                    Music_Stop(1);
                    g_MusicFlags &= ~MUSIC_WANT_STOP;
                }
                if ((g_MusicFlags & MUSIC_WANT_MAIN) && (g_MusicFlags & MUSIC_MAIN))
                    Music_Stop(0);
                if (g_MusicFlags & MUSIC_QUEUED)
                    Music_Resume(queued);
                else if (g_MusicFlags & MUSIC_MAIN)
                    Music_Resume(main);
            }
            g_MusicFlags &= 0xffffdfeb;
            c->flags &= 0xffffdfeb;
        }
        if (g_MusicFlags & MUSIC_END_JINGLE) {
            g_MusicFlags &= ~MUSIC_END_JINGLE;
            sndSeqVolume(0, 500, c->seqId, 1);
        }
    }
    if (g_MusicFlags & MUSIC_WANT_JINGLE)
        Music_StartJingle();
    else if (g_MusicFlags & (MUSIC_WANT_QUEUED | MUSIC_WANT_REQUEUE))
        Music_StartQueued();
    else if (g_MusicFlags & MUSIC_WANT_STOP)
        Music_ResumeMain();
    else if (g_MusicFlags & MUSIC_WANT_MAIN)
        Music_StartPending();
}
RE_HOOK(0x00456000, Music_Update);

static void Music_SetFades(MusicChannel* c, u8 crossfade, f32 seconds)
{
    if (crossfade) {
        c->fadeIn = seconds;
        c->fadeOut = hal_Rounded((long double)seconds * 0.25f);
    } else {
        c->fadeIn = c->fadeOut = hal_Rounded((long double)seconds * 0.5f);
    }
}

// Changes the main song.
void __fastcall Song_FadeTo(u16 song, u8 crossfade, f32 seconds)
{
    MusicChannel* c = &g_Music[0];
    if ((c->flags & MUSIC_FADING) || c->song == song)
        return;
    Music_SetFades(c, crossfade, seconds);
    c->nextSong = song;
    c->nextVolume = 0x7f;
    c->unk_10 = 0x41200000;     // 10.0f
    c->crossfade = crossfade;
    g_MusicFlags |= MUSIC_WANT_MAIN;
}
RE_HOOK(0x00456AA0, Song_FadeTo);

// Puts a song over the main one.
void __fastcall Song_Queue(u16 song, u8 crossfade, u32 unk, f32 seconds)
{
    MusicChannel* c = &g_Music[1];
    if (c->flags & MUSIC_FADING)
        return;
    c->crossfade = crossfade;
    Music_SetFades(c, crossfade, seconds);
    c->nextSong = song;
    c->unk_10 = unk;
    g_MusicFlags &= ~MUSIC_WANT_STOP;
    c->nextVolume = 0x7f;
    if (!(g_MusicFlags & MUSIC_QUEUED))
        g_MusicFlags |= MUSIC_WANT_QUEUED;
    else if (c->song != song)
        g_MusicFlags |= MUSIC_WANT_REQUEUE;
}
RE_HOOK(0x00456B40, Song_Queue);

// Ends the queued song.
void __fastcall Song_FadeOut(u8 crossfade, f32 seconds)
{
    MusicChannel* c = &g_Music[0];
    if (!(g_MusicFlags & MUSIC_QUEUED) || (c->flags & MUSIC_FADING))
        return;
    c->crossfade = crossfade;
    Music_SetFades(c, crossfade, seconds);
    g_MusicFlags |= MUSIC_WANT_STOP;
}
RE_HOOK(0x00456C10, Song_FadeOut);

// A jingle; with pause the song under it is continued afterwards.
void __fastcall Song_Play(u16 song, u8 pause, u8 volume)
{
    MusicChannel* c = &g_Music[2];
    c->nextSong = song;
    c->crossfade = 1;
    c->fadeOut = 0.0f;
    c->fadeIn = 0.0f;
    c->nextVolume = volume;
    g_MusicFlags |= MUSIC_WANT_JINGLE;
    if (pause)
        g_MusicFlags |= MUSIC_JINGLE_PAUSES;
}
RE_HOOK(0x00456CA0, Song_Play);

void __cdecl Song_EndJingle(void)
{
    if (g_MusicFlags & MUSIC_JINGLE)
        g_MusicFlags |= MUSIC_END_JINGLE;
    else if (g_MusicFlags & MUSIC_WANT_JINGLE)
        g_MusicFlags &= ~MUSIC_WANT_JINGLE;
}
RE_HOOK(0x00456D10, Song_EndJingle);
