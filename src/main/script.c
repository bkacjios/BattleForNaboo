// The interpreter of the level scripts, and the commands for flags, counters, timers and sounds.
#include "re/hook.h"
#include "ai/ai.h"
#include "ai/ai_script.h"
#include "main/object.h"
#include "main/random.h"
#include "main/script.h"
#include "main/speech.h"

#define g_LoopFlags        RE_GLOBAL(0x00543854, u32)
#define g_LevelCounters    RE_ARRAY(0x00542D54, s32)        // [0x80]
#define g_LevelFlags       RE_ARRAY(0x00543110, u32)        // [4]
#define g_Timers           RE_ARRAY(0x00542FB8, f32)        // [32]
#define g_TimersActive     RE_GLOBAL(0x005423E8, u32)
#define g_TimersExpired    RE_GLOBAL(0x00542D30, u32)
RE_VAR(0x0054C4B8, LevelFile*, g_Level);
#define g_SpeechChoices    RE_ARRAY(0x005483B8, u16)        // [8] for Script_SpeakOne
#define g_NumSpeechChoices RE_GLOBAL(0x00548556, u16)
#define g_ScriptSounds     RE_ARRAY(0x00522D14, u32)        // [11][3]
#define g_ScriptRadius     RE_GLOBAL(0x00548550, f32)        // of the commands naming an actor, 0: its group

enum { LOOP_CUTSCENES = 0x10000 };                          // nothing is heard while only the cutscenes are shown

RE_FUNC(0x00456AA0, void, __fastcall, Song_FadeTo, (u16 song, u8 a, f32 seconds));
RE_FUNC(0x00456B40, void, __fastcall, Song_Queue, (u16 song, u8 a, u32 b, f32 seconds));
RE_FUNC(0x00456C10, void, __fastcall, Song_FadeOut, (u8 a, f32 seconds));
RE_FUNC(0x00456CA0, void, __fastcall, Song_Play, (u16 song, u8 a, u8 volume));
RE_FUNC(0x00455DD0, void, __fastcall, Sound_StartAmbient, (u32 value));
RE_FUNC(0x00455E60, void, __cdecl, Sound_StopAmbient, (void));
RE_FUNC(0x00455910, u32, __fastcall, Sound_Add3dReverb, (const HalVec3* pos, const u32* sound));
RE_FUNC(0x004559F0, void, __fastcall, Sound_Play, (u8 pan, const u32* sound));

static inline u16 U16(const u8* p) { return *(const u16*)p; }
static inline u32 U32(const u8* p) { return *(const u32*)p; }

// {code, size, flag (with 0x80) or a player condition, wanted}
u8 __fastcall Script_If_Flag(const u8* cmd)
{
    u8 set;
    if (cmd[2] & 0x80)
        set = (g_LevelFlags[(cmd[2] >> 5) & 3] & (1u << (cmd[2] & 0x1f))) != 0;
    else
        set = Ai_IsTwo(cmd[2]);
    return cmd[3] ? set : set == 0;
}
RE_HOOK(0x0043FA30, Script_If_Flag);

u8 __fastcall Script_SetFlag(const u8* cmd)
{
    u32 flag = cmd[3] & 0x7f;
    if (cmd[2])
        g_LevelFlags[flag >> 5] |= 1u << (flag & 0x1f);
    else
        g_LevelFlags[flag >> 5] &= ~(1u << (flag & 0x1f));
    return 0;
}
RE_HOOK(0x0043FAB0, Script_SetFlag);

u8 __fastcall Script_If_Counter(const u8* cmd)
{
    s32 counter = g_LevelCounters[cmd[2] & 0x7f];
    s32 value = (s32)U32(cmd + 4);
    switch (cmd[3]) {
    case 0: return counter == value;
    case 1: return counter != value;
    case 2: return counter < value;
    case 3: return counter <= value;
    case 4: return counter > value;
    case 5: return counter >= value;
    }
    return 0;
}
RE_HOOK(0x0043FB30, Script_If_Counter);

u8 __fastcall Script_SetCounter(const u8* cmd)
{
    g_LevelCounters[cmd[3] & 0x7f] = (s32)U32(cmd + 4);
    return 0;
}
RE_HOOK(0x0043FBF0, Script_SetCounter);

u8 __fastcall Script_AddToCounter(const u8* cmd)
{
    if (cmd[4] == 0)
        g_LevelCounters[cmd[5] & 0x7f] += U16(cmd + 2);
    else
        g_LevelCounters[cmd[5] & 0x7f] -= U16(cmd + 2);
    return 0;
}
RE_HOOK(0x0043FC20, Script_AddToCounter);

u8 __fastcall Script_If_Timer(const u8* cmd)
{
    if (cmd[2] >= 32)
        return 0;
    u8 expired = (g_TimersExpired & (1u << cmd[2])) != 0;
    return cmd[3] ? expired : !expired;
}
RE_HOOK(0x0043FC90, Script_If_Timer);

u8 __fastcall Script_StartTimer(const u8* cmd)
{
    if (cmd[3] < 32) {
        g_Timers[cmd[3]] = *(const f32*)(cmd + 4);
        g_TimersActive |= 1u << cmd[3];
        g_TimersExpired &= ~(1u << cmd[3]);
    }
    return 0;
}
RE_HOOK(0x0043FCE0, Script_StartTimer);

u8 __fastcall Script_StopTimer(const u8* cmd)
{
    if (cmd[3] < 32) {
        g_TimersActive &= ~(1u << cmd[3]);
        g_TimersExpired &= ~(1u << cmd[3]);
    }
    return 0;
}
RE_HOOK(0x0043FD50, Script_StopTimer);

// Another line for the Script_SpeakOne that follows.
u8 __fastcall Script_AddSpeechChoice(const u8* cmd)
{
    if ((g_LoopFlags & LOOP_CUTSCENES) == 0 && U16(cmd + 2) != 0 && g_NumSpeechChoices < 8)
        g_SpeechChoices[g_NumSpeechChoices++] = U16(cmd + 2) - 1;
    return 0;
}
RE_HOOK(0x0043FDA0, Script_AddSpeechChoice);

// Says one of the lines at random. Quirk: writes a ninth choice after eight others.
u8 __fastcall Script_SpeakOne(const u8* cmd)
{
    if ((g_LoopFlags & LOOP_CUTSCENES) || U16(cmd + 2) == 0)
        return 0;
#ifdef RE_FIXES
    if (g_NumSpeechChoices < 8)
        g_SpeechChoices[g_NumSpeechChoices++] = U16(cmd + 2) - 1;
    s32 count = g_NumSpeechChoices;
#else
    g_SpeechChoices[g_NumSpeechChoices++] = U16(cmd + 2) - 1;
    s32 count = g_NumSpeechChoices;
#endif
    s32 pick = (s32)(Random_Float() * count);
    if (pick >= count)
        pick = count - 1;
    u8 priority = cmd[8];
    Speech_Play(g_SpeechChoices[pick], priority * 115 / 127, *(const f32*)(cmd + 4), priority < 0x40 ? 0 : 3);
    g_NumSpeechChoices = 0;
    return 0;
}
RE_HOOK(0x0043FDF0, Script_SpeakOne);

u8 __fastcall Script_SongFadeTo(const u8* cmd)
{
    if ((g_LoopFlags & LOOP_CUTSCENES) == 0 && cmd[2] != 0)
        Song_FadeTo(cmd[2] - 1, cmd[3], *(const f32*)(cmd + 4));
    return 0;
}
RE_HOOK(0x0043FEE0, Script_SongFadeTo);

u8 __fastcall Script_SongQueue(const u8* cmd)
{
    if ((g_LoopFlags & LOOP_CUTSCENES) == 0 && cmd[2] != 0)
        Song_Queue(cmd[2] - 1, cmd[3], U32(cmd + 4), *(const f32*)(cmd + 8));
    return 0;
}
RE_HOOK(0x0043FF20, Script_SongQueue);

u8 __fastcall Script_SongFadeOut(const u8* cmd)
{
    if ((g_LoopFlags & LOOP_CUTSCENES) == 0)
        Song_FadeOut(cmd[3], *(const f32*)(cmd + 4));
    return 0;
}
RE_HOOK(0x0043FF60, Script_SongFadeOut);

u8 __fastcall Script_SongPlay(const u8* cmd)
{
    if ((g_LoopFlags & LOOP_CUTSCENES) == 0)
        Song_Play(cmd[2] - 1, cmd[3] != 0, 0x7f);
    return 0;
}
RE_HOOK(0x0043FF90, Script_SongPlay);

// {code, size, actor + 1 (2 bytes; 0 = not at a place), sound}
u8 __fastcall Script_PlaySound(const u8* cmd, u32 unused, LevelActor* unused2)
{
    u8 sound = cmd[4];
    switch (sound) {
    case 2: Sound_StartAmbient(0x1f); return 0;
    case 7: Sound_StartAmbient(0x28); return 0;
    case 3:
    case 8: Sound_StopAmbient(); return 0;
    }
    u16 index = U16(cmd + 2);
    if (index != 0) {
        LevelActor* actor = g_Level->byId[index - 1];
        const ObjFrame* frame = actor->objId != 0xffff ? Obj_GetFrame(actor->objId) : NULL;
        const HalVec3* pos = frame != NULL ? (const HalVec3*)frame : &actor->pos;
        if (sound < 11)
            Sound_Add3dReverb(pos, &g_ScriptSounds[sound * 3]);
    } else if (sound < 11) {
        Sound_Play(0x40, &g_ScriptSounds[sound * 3]);
    }
    return 0;
}
RE_HOOK(0x0043FFD0, Script_PlaySound);

enum { CONDITION_OR = 7 };

static u8 TestCondition(const u8* cmd, u32 arg, LevelActor* actor)
{
    switch (cmd[0]) {
    case 1:  return Script_If_Random(cmd);
    case 2:  return Script_If_Lives(cmd);
    case 3:  return Script_If_InGroup(cmd, arg, actor);
    case 4:  return Script_If_Config118(cmd);
    case 5:  return Script_If_Health(cmd, arg, actor);
    case 6:  return Script_If_Heading(cmd, arg, actor);
    case 8:  return Script_If_Timer(cmd);
    case 9:  return Script_If_Counter(cmd);
    case 10: return Script_If_Flag(cmd);
    }
    return 0;
}

// Nonzero: the block stays active.
static u8 RunCommand(const u8* cmd, u32 arg, LevelActor* actor)
{
    switch (cmd[0]) {
    case 0x00: return Script_Clear_54A1A0(cmd);
    case 0x01: return Script_AddToSet(cmd);
    case 0x02: return Script_HideBorder(cmd);
    case 0x03: return Script_ShowBorder(cmd);
    case 0x04: return Script_FadeBorder(cmd);
    case 0x05: return Script_NoSky(cmd);
    case 0x06: return Script_Set_55B654(cmd);
    case 0x07: return Script_Explosion(cmd);
    case 0x08: return Script_ClearVector(cmd);
    case 0x09: return Script_SetVector(cmd);
    case 0x0a: return Script_Call_441130(cmd);
    case 0x0b: return Script_Call_441150(cmd);
    case 0x0c: return Script_CutsceneDelayed(cmd);
    case 0x0d: return Script_Cutscene(cmd);
    case 0x0e: return Script_Call_4410B0(cmd);
    case 0x0f: return Script_Send_440F00(cmd, arg, actor);
    case 0x10: return Script_Send_440ED0(cmd, arg, actor);
    case 0x11: return Script_Send_440EA0(cmd, arg, actor);
    case 0x12: return Script_PlaySound(cmd, arg, actor);
    case 0x13: return Script_SongPlay(cmd);
    case 0x14: return Script_SongFadeOut(cmd);
    case 0x15: return Script_SongQueue(cmd);
    case 0x16: return Script_SongFadeTo(cmd);
    case 0x17: return Script_SpeakOne(cmd);
    case 0x19: return Script_AddSpeechChoice(cmd);
    case 0x1a: return Script_SetActorFlag1000(cmd, arg, actor);
    case 0x1b: return Script_SetBits5438C9(cmd);
    case 0x1c: return Script_RadarAlert(cmd, arg, actor);
    case 0x1d: return Script_SetStats15(cmd);
    case 0x1e: return Script_EndLevel(cmd);
    case 0x1f: return Script_Send_440E70(cmd, arg, actor);
    case 0x20: return Script_Send_440E40(cmd, arg, actor);
    case 0x21: return Script_Send_440920(cmd, arg, actor);
    case 0x22: return Script_Spawn(cmd, arg, actor);
    case 0x23: return Script_SetRadius(cmd);
    case 0x24: return Script_SetCondition18(cmd, arg, actor);
    case 0x25: return Script_Requeue(cmd, arg, actor);
    case 0x26: return Script_Despawn(cmd, arg, actor);
    case 0x27: return Script_Damage(cmd, arg, actor);
    case 0x28: return Script_SetByte48(cmd, arg, actor);
    case 0x29: return Script_SetMode48(cmd, arg, actor);
    case 0x2a: return Script_Set_54C6F8(cmd);
    case 0x2b: return Script_SetMode120(cmd);
    case 0x2c: return Script_Call_48D9C0(cmd, arg, actor);
    case 0x2f: return 1;                                    // stay active
    case 0x30: return Script_StopTimer(cmd);
    case 0x31: return Script_StartTimer(cmd);
    case 0x32: return Script_SetCounter(cmd);
    case 0x33: return Script_AddToCounter(cmd);
    case 0x34: return Script_SetFlag(cmd);
    }
    return 0;
}

// Runs the commands of every active block whose conditions hold. The conditions of a block are joined by "and";
// CONDITION_OR starts an alternative. A block that ran is inactive unless keepActive or a command says otherwise.
u8 __fastcall Script_Run(ScriptBlock* block, u8 keepActive, u32 arg, LevelActor* actor)
{
    g_NumSpeechChoices = 0;
    for (; block->numConditions != 0 || block->numCommands != 0; block = (ScriptBlock*)((u8*)block + block->size * 4 + 4)) {
        if (!block->active)
            continue;
        const u8* cmd = (const u8*)(block + 1);
        u8 holds = 1;
        for (s32 left = block->numConditions; left > 0; left--) {
            if (cmd[0] == CONDITION_OR) {
                if (holds) {
                    for (; left > 1; left--)                // the rest does not matter
                        cmd += cmd[1] * 4;
                } else {
                    holds = left > 1;
                }
            } else if (holds) {
                holds = TestCondition(cmd, arg, actor);
            }
            cmd += cmd[1] * 4;
        }
        if (!holds)
            continue;
        g_ScriptRadius = 0.0f;
        s32 commands = block->numCommands;
        block->active = keepActive;
        for (; commands > 0; commands--) {
            if (RunCommand(cmd, arg, actor))
                block->active = 1;
            cmd += cmd[1] * 4;
        }
    }
    return 1;
}
RE_HOOK(0x0043F420, Script_Run);
