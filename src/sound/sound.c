// Sound: loading, the listener, positional effects and the ambient loop (0x454D90-0x455FD0). Level songs are loaded
// here too; the music's state machine is in music.c.
#include "sound/sound.h"

#include "camera/camera.h"
#include "craft/craft_vars.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "main/hal_helper.h"
#include "main/random.h"

RE_FUNC(0x00504644, int, __cdecl, crt_sprintf, (char* out, const char* format, ...));
RE_FUNC(0x004C6D70, void, __cdecl, Options_ApplyVolumes, (void));
RE_FUNC(0x00488FF0, x87_ret, __fastcall, Players_GetExtent, (u32 n));

typedef struct SongSlot {
    u32 id;                     // 0xffffffff is free
    void* data;
} SongSlot;

typedef struct SongInfo {
    u16 id, group;              // id 0xffff ends the table
} SongInfo;

#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
#define g_HasGround         RE_GLOBAL(0x0054310C, u8)
#define g_LevelHasRooms     RE_GLOBAL(0x00542D35, u8)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_GameConfig        RE_ARRAY(0x0054C700, CraftVars*)

#define SONG_SLOTS 16

#define g_LoopSounds        RE_ARRAY(0x005220B4, LoopSound)
#define g_MachineMoveSounds        RE_ARRAY(0x00522774, MoveSound)
#define g_SongInfo          RE_ARRAY(0x00527628, SongInfo)
#define g_AmbientPlaying    RE_GLOBAL(0x00549128, u8)
#define g_SongGroupsLoaded  RE_ARRAY(0x0054912C, u16)               // 0xffff ends it
#define g_Reverb            RE_GLOBAL(0x0054914C, u8)
#define g_AmbientVid        RE_GLOBAL(0x00549150, u32)
#define g_Listener          RE_GLOBAL(0x00549158, HalVec3)          // its position
RE_VAR(0x00549168, SND_LISTENER [1], g_SoundListener);
RE_VAR_DEF(0x00549168, 0x88, SND_LISTENER [1], g_SoundListener);
RE_VAR(0x005491F0, u8*, g_SoundProject);
RE_VAR_DEF(0x005491F0, 4, u8*, g_SoundProject);
RE_VAR(0x005491F4, void*, g_SoundPool);
RE_VAR_DEF(0x005491F4, 4, void*, g_SoundPool);
#define g_ListenerFwd       RE_GLOBAL(0x005491F8, HalVec3)
#define g_ListenerUp        RE_GLOBAL(0x00549208, HalVec3)
RE_VAR(0x00549214, SDIR_ENTRY*, g_SoundSampleDir);
RE_VAR_DEF(0x00549214, 4, SDIR_ENTRY*, g_SoundSampleDir);
#define g_ListenerPrev      RE_GLOBAL(0x00549218, HalVec3)
RE_VAR(0x00549228, SongSlot [SONG_SLOTS], g_SongSlots);
RE_VAR_DEF(0x00549228, 0x80, SongSlot [SONG_SLOTS], g_SongSlots);
#define g_AmbientSound      RE_GLOBAL(0x005492A8, u32)
#define g_ListenerVel       RE_GLOBAL(0x005492B0, HalVec3)
RE_VAR(0x005492BC, u8*, g_SoundSamples);
RE_VAR_DEF(0x005492BC, 4, u8*, g_SoundSamples);
#define g_ReverbLevel       RE_GLOBAL(0x005492C0, f32)              // 0 to 1

#define NO_SONG 0xffff

#define VEC(v) ((const SND_FVECTOR*)&(v))

void __cdecl Sound_Init(void)
{
    for (s32 i = 0; i < SONG_SLOTS; i++)
        g_SongSlots[i].id = 0xffffffff;
    g_SongGroupsLoaded[0] = NO_SONG;
    g_SoundProject = Data_LoadResourceEx("sound/proj", 0);
    g_SoundPool = Data_LoadResourceEx("sound/pool", 0);
    g_SoundSampleDir = Data_LoadResourceEx("sound/sdir", 0);
    if (g_SoundSamples == NULL) {
        // the samples stay in memory between missions; the file is scrambled
        g_SoundSamples = Data_LoadResourceEx("sound/samp", 0x20);
        u32 length = gsys_GetResourceLength(g_LevelResGroup, "sound/samp");
        Random_SetSeed(0xf5);
        for (u32 i = 0; i < length; i++)
            g_SoundSamples[i] ^= (u8)Random_Next();
    }
    sndPushGroup(g_SoundProject, 0, g_SoundSamples, g_SoundSampleDir, g_SoundPool);
    sndVolume(0, 0, 0xfe);
    sndVolume(0, 0, 0xfd);
    Options_ApplyVolumes();
    g_Reverb = 0;
}
RE_HOOK(0x00454D90, Sound_Init);

// Sums the sample file and throws the sum away: the check it was for is gone from this build.
void __cdecl Sound_Checksum(void)
{
    u32 length = gsys_GetResourceLength(g_LevelResGroup, "sound/samp");
    u8 sum = 0;
    for (u32 i = 0; i < length; i++)
        sum += g_SoundSamples[i];
    (void)sum;
}
RE_HOOK(0x00454ED0, Sound_Checksum);

// Sets the listener up where the camera is.
void __cdecl Audio_UpdateListener(void)
{
    f32 unit = hal_Rounded(Sfx_GetDistanceUnit());
    f32 speed;
    if (g_InCutscene)
        speed = 1650.0f;
    else if (g_HasGround)
        speed = 420.0f;
    else if (g_LevelHasRooms)
        speed = 500.0f;
    else
        speed = 1000.0f;
    const Camera* cam = Camera_Get(0);
    g_Listener = cam->body.frame.pos;
    g_ListenerFwd = cam->body.frame.fwd;
    g_ListenerUp.x = -cam->body.frame.up.x;
    g_ListenerUp.y = -cam->body.frame.up.y;
    g_ListenerUp.z = -cam->body.frame.up.z;
    g_ListenerVel.x = 0.0f;
    g_ListenerVel.y = 0.0f;
    g_ListenerVel.z = 0.0f;
    f32 surround = hal_Rounded((long double)unit * 50.0f);
    // Quirk: the direction of flight is given as the velocity.
    sndAddListener(g_SoundListener, VEC(g_Listener), VEC(g_ListenerFwd), VEC(g_ListenerFwd), VEC(g_ListenerUp),
                   surround, surround, speed, 0, 0x7f);
}
RE_HOOK(0x00454F10, Audio_UpdateListener);

void __cdecl Sound_RemoveListener(void)
{
    sndRemoveListener(g_SoundListener);
}
RE_HOOK(0x00455070, Sound_RemoveListener);

void __cdecl Sound_Shutdown(void)
{
    sndSilence();
    while (!sndIsIdle())
        ;
    gsys_free(g_SoundProject);
    gsys_free(g_SoundPool);
    gsys_free(g_SoundSampleDir);
}
RE_HOOK(0x00455090, Sound_Shutdown);

// The sample group of a song; a song that is not listed gets the end marker's.
u16 __fastcall Sound_SongGroup(u16 song)
{
    s32 i = 0;
    while (g_SongInfo[i].id != NO_SONG && g_SongInfo[i].id != song)
        i++;
    return g_SongInfo[i].group;
}
RE_HOOK(0x004551A0, Sound_SongGroup);

void __fastcall Sound_LoadSongGroup(u16 song)
{
    u16 group = Sound_SongGroup(song);
    s32 i = 0;
    while (g_SongGroupsLoaded[i] != NO_SONG) {
        if (g_SongGroupsLoaded[i] == group)
            return;
        i++;
    }
    g_SongGroupsLoaded[i] = group;
    g_SongGroupsLoaded[i + 1] = NO_SONG;
    sndPushGroup(g_SoundProject, group, g_SoundSamples, g_SoundSampleDir, g_SoundPool);
}
RE_HOOK(0x004550E0, Sound_LoadSongGroup);

static s32 Sound_FindSlot(u32 song)
{
    for (s32 i = 0; i < SONG_SLOTS; i++)
        if (g_SongSlots[i].id == song)
            return i;
    return -1;
}

u32 __fastcall Sound_SongPlay(u16 song, SND_PLAYPARA* para)
{
    s32 i = Sound_FindSlot(song);
    if (i < 0)
        return 0xffffffff;
    return sndSeqPlay(Sound_SongGroup(song), song, g_SongSlots[i].data, para, 0);
}
RE_HOOK(0x004551E0, Sound_SongPlay);

// Loads a song's score into a free slot. False without a free slot or for a song that is not listed.
u32 __fastcall Audio_LoadSong(u32 song)
{
    if (Sound_FindSlot(song) >= 0)
        return 1;
    for (s32 i = 0; i < SONG_SLOTS; i++) {
        if (g_SongSlots[i].id != 0xffffffff)
            continue;
        for (s32 n = 0; g_SongInfo[n].id != NO_SONG; n++) {
            if (g_SongInfo[n].id != song)
                continue;
            char name[24];
            crt_sprintf(name, "sound/s_%03d", n);
            u32 length = gsys_GetResourceLength(g_LevelResGroup, name);
            g_SongSlots[i].data = gsys_malloc(length, 0);
            s32 res = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
            gsys_GetData(g_GameThreadId, NULL, res, 0, length, g_SongSlots[i].data);
            gsys_UnloadResource(g_GameThreadId, res);
            g_SongSlots[i].id = song;
            return 1;
        }
    }
    return 0;
}
RE_HOOK(0x00455250, Audio_LoadSong);

// Frees a song, or all of them for 0xffffffff.
void __fastcall Sound_FreeSong(u32 song)
{
    for (s32 i = 0; i < SONG_SLOTS; i++) {
        if (song == 0xffffffff ? g_SongSlots[i].id != 0xffffffff : g_SongSlots[i].id == song) {
            gsys_free(g_SongSlots[i].data);
            g_SongSlots[i].id = 0xffffffff;
        }
    }
}
RE_HOOK(0x00455390, Sound_FreeSong);

void* __fastcall Sound_SongData(u32 song)
{
    s32 i = Sound_FindSlot(song);
    return i < 0 ? NULL : g_SongSlots[i].data;
}
RE_HOOK(0x00455410, Sound_SongData);

// Moves the listener with the first camera and gives it the camera's velocity.
void __stdcall Sound_UpdateListener(f32 dt)
{
    const Camera* cam = Camera_Get(0);
    g_ListenerPrev = g_Listener;
    g_Listener = cam->body.frame.pos;
    g_ListenerFwd = cam->body.frame.fwd;
    g_ListenerUp.x = -cam->body.frame.up.x;
    g_ListenerUp.y = -cam->body.frame.up.y;
    g_ListenerUp.z = -cam->body.frame.up.z;
    if (dt > 0.0f) {
        g_ListenerVel.x = hal_Rounded(((long double)g_Listener.x - g_ListenerPrev.x) / dt);
        g_ListenerVel.y = hal_Rounded(((long double)g_Listener.y - g_ListenerPrev.y) / dt);
        g_ListenerVel.z = hal_Rounded(((long double)g_Listener.z - g_ListenerPrev.z) / dt);
    } else {
        g_ListenerVel.x = 0.0f;
        g_ListenerVel.y = 0.0f;
        g_ListenerVel.z = 0.0f;
    }
    // a jump of the camera is not a movement
    long double speed = hal_VecLength(&g_ListenerVel);
    if (!__builtin_isgreaterequal((long double)g_SoundListener->soundSpeed * 0.98f, speed)) {
        g_ListenerVel.x = 0.0f;
        g_ListenerVel.y = 0.0f;
        g_ListenerVel.z = 0.0f;
    }
    sndUpdateListener(g_SoundListener, VEC(g_Listener), VEC(g_ListenerVel), VEC(g_ListenerFwd), VEC(g_ListenerUp),
                      0x7f);
}
RE_HOOK(0x00455450, Sound_UpdateListener);

// Puts the listener on the camera without a velocity, after a cut.
void __cdecl Sound_SnapListener(void)
{
    const Camera* cam = Camera_Get(0);
    if (cam == NULL)
        return;
    g_ListenerPrev = cam->body.frame.pos;
    g_Listener = cam->body.frame.pos;
}
RE_HOOK(0x00455610, Sound_SnapListener);

void __fastcall Sound_SetReverb(u8 reverb)
{
    g_Reverb = reverb;
}
RE_HOOK(0x00455660, Sound_SetReverb);

u8 __cdecl Sound_GetReverb(void)
{
    return g_Reverb;
}
RE_HOOK(0x00455680, Sound_GetReverb);

// The level's factor on the distance a sound carries.
x87_ret __cdecl Sfx_GetDistanceUnit(void)
{
    switch (g_StartLevel) {
    case 1:
    case 15:
    case 18:
    case 21:
        return 0.4f;
    case 20:
        return 5.0f;
    default:
        return 1.0f;
    }
}
RE_HOOK(0x004556A0, Sfx_GetDistanceUnit);

// Fades the reverb to what the place asks for: in the city, more the closer the players are to the ground's middle.
void __stdcall Sound_UpdateReverb(f32 dt)
{
    long double target;
    if (g_StartLevel == 1 || g_StartLevel == 15) {
        long double extent = Players_GetExtent(0);
        if (!__builtin_isgreaterequal(extent, (long double)0.34f))
            target = 1.0f;
        else if (!__builtin_isgreaterequal(extent, (long double)0.58f))
            target = 0.8f;
        else
            target = 0.0f;
        if (g_StartLevel == 15)
            target *= 0.7f;
    } else if (g_StartLevel == 8) {
        target = 0.8f;
    } else {
        target = 0.0f;
    }
    if (__builtin_islessgreater((long double)g_ReverbLevel, target)) {
        long double step = (long double)dt * 3.0f;
        if ((long double)g_ReverbLevel < target) {
            long double up = step + g_ReverbLevel;
            g_ReverbLevel = hal_Rounded(up);
            if (up > target)
                g_ReverbLevel = hal_Rounded(target);
        } else {
            long double down = g_ReverbLevel - step;
            g_ReverbLevel = hal_Rounded(down);
            if (down < target)
                g_ReverbLevel = hal_Rounded(target);
        }
    }
    Sound_SetReverb((u8)(s32)((long double)g_ReverbLevel * 127.0f));
}
RE_HOOK(0x00455720, Sound_UpdateReverb);

// Gives the player's craft's engine sound the reverb (first level only).
void __fastcall Sound_ReverbOnCraft(u32 player)
{
    const CraftVars* vars = player < 2 ? g_GameConfig[player] : NULL;
    const CraftObj* craft = vars->obj;
    if (craft->emitterOn != 0 && g_StartLevel == 1) {
        u8 reverb = g_Reverb;
        sndFXReverb(sndCheckEmitter(&craft->emitter), reverb);
    }
}
RE_HOOK(0x00455850, Sound_ReverbOnCraft);

static u32 Sound_Add(const HalVec3* pos, const LoopSound* sound)
{
    f32 distance = hal_Rounded(Sfx_GetDistanceUnit() * sound->maxDistance);
    return sndAddEmitter(NULL, (const SND_FVECTOR*)pos, RE_ARRAY(0x0051AB38, SND_FVECTOR), distance, sound->comp, 0,
                         sound->fxId, sound->maxVol, sound->minVol, NULL);
}

// A sound at a fixed place that is not followed afterwards.
void __fastcall Sound_Add3d(const HalVec3* pos, const LoopSound* sound)
{
    Sound_Add(pos, sound);
}
RE_HOOK(0x004558C0, Sound_Add3d);

u32 __fastcall Sound_Add3dReverb(const HalVec3* pos, const LoopSound* sound)
{
    u32 vid = Sound_Add(pos, sound);
    if (vid != 0xffffffff && g_Reverb != 0)
        sndFXReverb(vid, g_Reverb);
    return vid;
}
RE_HOOK(0x00455910, Sound_Add3dReverb);

void __fastcall Sfx_PlayAt(const HalVec3* pos, u32 sound)
{
    Sound_Add3dReverb(pos, &g_LoopSounds[sound]);
}
RE_HOOK(0x00455990, Sfx_PlayAt);

u32 __fastcall Sound_PlayPan(u8 pan, u32 sound)
{
    return sndFXStart(g_LoopSounds[sound].fxId, g_LoopSounds[sound].maxVol, pan, 0);
}
RE_HOOK(0x004559B0, Sound_PlayPan);

u32 __fastcall Sound_Play(u8 pan, const LoopSound* sound)
{
    return sndFXStart(sound->fxId, sound->maxVol, pan, 0);
}
RE_HOOK(0x004559F0, Sound_Play);

u32 __fastcall Sound_PlayMoveSound(u8 pan, u32 sound)
{
    return sndFXStart(g_MachineMoveSounds[sound].fxId, g_MachineMoveSounds[sound].maxVol, pan, 0);
}
RE_HOOK(0x00455A20, Sound_PlayMoveSound);

void __fastcall Sfx_AddEmitter(SND_EMITTER* em, const HalVec3* pos, const HalVec3* dir, u32 sound)
{
    const MoveSound* s = &g_MachineMoveSounds[sound];
    f32 distance = hal_Rounded(Sfx_GetDistanceUnit() * s->maxDistance);
    if (s->group != 0)
        sndAddEmitterEx(em, (const SND_FVECTOR*)pos, (const SND_FVECTOR*)dir, distance, s->comp, 0xf, s->fxId,
                        s->group, s->maxVol, s->minVol, NULL);
    else
        sndAddEmitter(em, (const SND_FVECTOR*)pos, (const SND_FVECTOR*)dir, distance, s->comp, 0xf, s->fxId,
                      s->maxVol, s->minVol, NULL);
}
RE_HOOK(0x00455A60, Sfx_AddEmitter);

void __fastcall Sfx_MoveEmitter(SND_EMITTER* em, const HalVec3* pos, const HalVec3* dir, u32 sound)
{
    sndUpdateEmitter(em, (const SND_FVECTOR*)pos, (const SND_FVECTOR*)dir, g_MachineMoveSounds[sound].maxVol, NULL);
}
RE_HOOK(0x00455B40, Sfx_MoveEmitter);

// How far the emitter's speed is into the sound's speed range.
static long double Sfx_SpeedFactor(const SND_EMITTER* em, const MoveSound* s)
{
    long double speed = __builtin_sqrtl((long double)em->dir.x * em->dir.x + (long double)em->dir.y * em->dir.y
                                        + (long double)em->dir.z * em->dir.z);
    return (speed - s->speedBase) / s->speedRange;
}

u32 __fastcall Sfx_BendBySpeed(SND_EMITTER* em, u32 sound)
{
    u32 vid = sndCheckEmitter(em);
    if (vid == 0xffffffff)
        return 0;
    const MoveSound* s = &g_MachineMoveSounds[sound];
    s32 bend = (s32)(Sfx_SpeedFactor(em, s) * s->bend);
    if (bend < 0)
        bend = 0;
    else if (bend > 0x3fff)
        bend = 0x3fff;
    return sndFXPitchBend(vid, bend);
}
RE_HOOK(0x00455B70, Sfx_BendBySpeed);

// Moves an emitter with a volume between lowVol and highVol by its speed, eased through *current if given.
u32 __fastcall Sfx_UpdateBySpeed(SND_EMITTER* em, u32 sound, u8 lowVol, u8 highVol, f32* current, f32 dt)
{
    const MoveSound* s = &g_MachineMoveSounds[sound];
    long double t = Sfx_SpeedFactor(em, s);
    if (current != NULL) {
        long double step = (long double)dt * 0.6f;
        if (t > *current) {
            long double up = step + *current;
            *current = hal_Rounded(up);
            if (!(up <= t))
                *current = hal_Rounded(t);
        } else {
            long double down = *current - step;
            *current = hal_Rounded(down);
            if (!__builtin_isgreaterequal(down, t))
                *current = hal_Rounded(t);
        }
        t = *current;
    }
    s32 volume = (s32)((highVol - lowVol) * t) + lowVol;
    if (volume > 0x7f)
        volume = 0x7f;
    else if (volume < 0)
        volume = 0;
    u8 scaled = (u8)(s32)((long double)(s->maxVol * volume) * (1.0f / 127.0f));
    return sndUpdateEmitter(em, &em->pos, &em->dir, scaled, NULL);
}
RE_HOOK(0x00455C40, Sfx_UpdateBySpeed);

u32 __fastcall Sfx_Bend(SND_EMITTER* em, u16 bend)
{
    u32 vid = sndCheckEmitter(em);
    if (vid == 0xffffffff)
        return 0;
    return sndFXPitchBend(vid, bend);
}
RE_HOOK(0x00455D80, Sfx_Bend);

void __cdecl Sound_AllowAmbient(void)
{
    g_AmbientPlaying = 0;
}
RE_HOOK(0x00455DB0, Sound_AllowAmbient);

void __cdecl Sound_PlayAmbient(void)
{
    g_AmbientVid = sndFXStart(g_MachineMoveSounds[g_AmbientSound].fxId, g_MachineMoveSounds[g_AmbientSound].maxVol, 0x40, 0);
    g_AmbientPlaying = 1;
}
RE_HOOK(0x00455E00, Sound_PlayAmbient);

// Starts a looping sound at the middle, unless one plays already.
void __fastcall Sound_StartAmbient(u32 sound)
{
    if (!g_AmbientPlaying) {
        g_AmbientSound = sound;
        Sound_PlayAmbient();
    }
}
RE_HOOK(0x00455DD0, Sound_StartAmbient);

// Restarts the loop if its voice was taken.
void __cdecl Sound_KeepAmbient(void)
{
    if (g_AmbientPlaying && sndFXCheck(g_AmbientVid) == 0xffffffff)
        Sound_PlayAmbient();
}
RE_HOOK(0x00455E30, Sound_KeepAmbient);

void __cdecl Sound_StopAmbient(void)
{
    if (g_AmbientPlaying) {
        sndFXKeyOff(g_AmbientVid);
        g_AmbientPlaying = 0;
    }
}
RE_HOOK(0x00455E60, Sound_StopAmbient);
