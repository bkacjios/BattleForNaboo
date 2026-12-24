// The radio call-outs about the kinds of targets of a level.
#include "ai/callouts.h"
#include "main/random.h"
#include "main/speech.h"

#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_InCutscene        RE_GLOBAL(0x005430FC, u8)
#define g_CalloutUsers      RE_ARRAY(0x00549E18, u8)           // [6] objects of each set
#define g_CalloutTime       RE_GLOBAL(0x00549E20, f32)         // since the last line
#define g_CalloutGap        RE_GLOBAL(0x0051AFD4, f32)         // 15
#define g_CalloutCounts     RE_ARRAY(0x00527E14, u32)          // [6]
#define g_CalloutLines      RE_ARRAY(0x00527E84, u32)          // [6] const u32*: speech ids + 1

void __cdecl AiCallouts_Reset(void)
{
    g_CalloutTime = g_CalloutGap;
    RE_GLOBAL(0x00549E18, u32) = 0;
    RE_GLOBAL(0x00549E1C, u16) = 0;
}
RE_HOOK(0x0046F370, AiCallouts_Reset);

void __stdcall AiCallouts_Tick(f32 dt)
{
    g_CalloutTime = g_CalloutTime + dt;
}
RE_HOOK(0x0046F3A0, AiCallouts_Tick);

// The set of lines for a new object of a kind, or 0xff; which sets a kind gets depends on the level.
u8 __fastcall AiCallouts_Assign(s32 kind)
{
    u8* users = (u8*)g_CalloutUsers;
    if (g_InCutscene)
        return 0xff;
    switch (g_StartLevel) {
    case 1:
    case 2:
    case 3:
        goto set0;
    case 4:
        if (kind == 0x2a)
            goto set3;
        return 0xff;
    case 5:
        if (kind == 0x2a)
            goto set3;
        if (kind == 2)
            goto set1;
        if (kind == 0x45)
            goto set2;
        if (users[1] != 0)
            goto set0;
        users[1] = 1;
        return 1;
    case 6:
    case 7:
    case 11:
    case 12:
        if (kind == 0x45)
            goto set2;
        if (users[0] == 0) {
            users[0] = 1;
            return 0;
        }
        if (users[3] != 0)
            goto set4;
        users[3] = 1;
        return 3;
    case 10:
        if (kind != 3)
            goto set4;
        goto set1;
    case 9:
        goto set1;
    case 14:
        if (kind != 1)
            goto set4;
        users[5]++;
        return 5;
    case 15:
        if (kind != 1 || users[2] != 0)
            goto set4;
        users[2] = 1;
        return 2;
    case 16:
        goto set4;
    default:
        return 0xff;
    }
set0:
    users[0]++;
    return 0;
set1:
    users[1]++;
    return 1;
set2:
    users[2]++;
    return 2;
set3:
    users[3]++;
    return 3;
set4:
    users[4]++;
    return 4;
}
RE_HOOK(0x0046F3D0, AiCallouts_Assign);

void __fastcall AiCallout_Release(AiCallout* c)
{
    if ((u8)c->set != 0xff)
        g_CalloutUsers[c->set]--;
}
RE_HOOK(0x0046F5A0, AiCallout_Release);

void __fastcall AiCallout_Init(AiCallout* c, s32 kind)
{
    c->set = (s8)AiCallouts_Assign(kind);
    if ((u8)c->set == 0xff)
        return;
    s32 set = c->set;
    c->left = 0;
    for (u32 i = 0; i < g_CalloutCounts[set]; i++)
        c->left |= (u8)(1 << i);
    c->unk_04 = 0;
    c->canReplace = 0;
    c->replaced = 0;
}
RE_HOOK(0x0046F5C0, AiCallout_Init);

// Speaks one of the lines left, from a random one on.
void __fastcall AiCallout_Speak(AiCallout* c)
{
    if (g_InCutscene || (u8)c->set == 0xff || !(g_CalloutTime >= 15.0f))
        return;
    u32 n = g_CalloutCounts[c->set];
    u32 i = (u32)(s32)(s16)Random_Next() % n;
    if (c->replaced == 0 && c->canReplace != 0 && c->left == 0) {
        c->replaced = 1;
        c->left = (u8)(1 << (i & 0x1f));
    }
    u32 left = c->left;
    if (left == 0)
        return;
    u32 tries = 0;
    while (!(left & (1u << (i & 0x1f)))) {
        if (++i >= n)
            i = 0;
        if (++tries >= n)
            return;
    }
    Speech_Play(((const u32*)RE_IMAGE_PTR(g_CalloutLines[c->set]))[i] - 1, 0x73, 0.0f, 1);
    g_CalloutTime = 0.0f;
    c->left &= (u8)~(1 << (i & 0x1f));
}
RE_HOOK(0x0046F630, AiCallout_Speak);
