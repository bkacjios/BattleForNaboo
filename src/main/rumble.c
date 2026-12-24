// Force feedback for the players' craft. An effect with a higher number takes precedence over a lower one.
#include "re/hook.h"
#include "main/game_flags.h"
#include "gsys/input.h"
#include "main/rumble.h"
#ifdef RE_SDL
#include "sdl/input.h"
#include "main/game_flags.h"
#endif

#define g_LoopFlags         RE_GLOBAL(0x00543854, u32)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_LoopMode          RE_GLOBAL(0x00543858, u32)

RE_FUNC(0x00424D00, u8, __cdecl, gsys_FFStub_424d00, (void));

enum { RUMBLES = 13, RUMBLE_STEPS = 20 };

// The effects handed to gsys, with their envelopes.
typedef struct Rumble {
    u16 type;
    u16 count;                      // steps of the envelope
    u16* length;                    // grows from step to step
    u16* strength;                  // and this one falls
} Rumble;                           // 0x0c
RE_LAYOUT32(Rumble, 0xc);

RE_VAR(0x0055D6A0, Rumble [RUMBLES], g_Rumbles);
RE_VAR_DEF(0x0055D6A0, 0x9c, Rumble [RUMBLES], g_Rumbles);
#define g_RumbleLengths     ((u16(*)[RUMBLE_STEPS])RE_ADDR(0x0055D498))
#define g_RumbleStrengths   ((u16(*)[RUMBLE_STEPS])RE_ADDR(0x0055D290))

#define k_Types             RE_ARRAY(0x005331CC, u16)       // [joystick]
#define k_Counts            RE_ARRAY(0x005331E8, u16)       // [joystick]
#define k_Lengths           RE_ARRAY(0x00533204, u16)       // [effect]
#define k_Strengths         RE_ARRAY(0x00533220, u16)       // [effect]

// The variables of player n's craft, and the two words of the effect playing.
static CraftObj* CraftOf(Players* players, u32 n)
{
    CraftVars* craft = n < 2 ? players->craft[n] : NULL;
    return craft->obj;
}

void __thiscall Players_Rumble(Players* players, u32 n, s32 effect)
{
    CraftObj* v = CraftOf(players, n);
    if (!(v->sinceTouch >= 0.5f))
        return;
    if ((g_LoopFlags & (LOOP_HANGAR | LOOP_CUTSCENES)) || g_LoopMode != LOOPMODE_PLAY || g_InCutscene)
        return;
#ifdef RE_SDL
    if (sdl_FFPlaying() <= effect)
        sdl_FFPlay((u32)effect);
    return;
#endif
    if ((s32)v->unk_41c > effect && gsys_FFIsEffectValid(n))
        return;
    int* id = (int*)&v->unk_418;
    if (*id != -1)
        gsys_FFStopEffect(*id);
    *id = gsys_FFPlayEffect((u8)n, &g_Rumbles[effect].type);
    if (*id != -1)
        v->unk_41c = effect;
}
RE_HOOK(0x004EF910, Players_Rumble);

void __thiscall Players_StopRumble(Players* players, u32 n)
{
#ifdef RE_SDL
    sdl_FFStopAll();
#endif
    CraftObj* v = CraftOf(players, n);
    int* id = (int*)&v->unk_418;
    if (*id != -1) {
        gsys_FFStopEffect(*id);
        *id = -1;
        v->unk_41c = 0;
    }
}
RE_HOOK(0x004EF9E0, Players_StopRumble);

void __thiscall Players_InitRumble(Players* players, u32 n)
{
    CraftObj* v = CraftOf(players, n);
    gsys_FFStopAll(0);
    gsys_FFStub_424d00();
    v->unk_418 = -1;
    v->unk_41c = 0;
    u16 type = k_Types[n], count = k_Counts[n];
    for (int i = 0; i < RUMBLES; i++) {
        Rumble* r = &g_Rumbles[i];
        r->type = type;
        r->count = count;
        r->length = g_RumbleLengths[i];
        r->strength = g_RumbleStrengths[i];
        long double length = k_Lengths[i], strength = k_Strengths[i];
        for (u32 j = 0; j < count; j++) {
            g_RumbleLengths[i][j] = (u16)(s32)length;
            g_RumbleStrengths[i][j] = (u16)(s32)strength;
            length *= RE_GLOBAL(0x0051AEB0, f32);       // 1.1
            strength *= RE_GLOBAL(0x0051A954, f32);     // 0.9
        }
    }
}
RE_HOOK(0x004EFA30, Players_InitRumble);
