// Control parameters of the craft. The nine fixed sets differ only in three switches.
#include "re/hook.h"
#include "main/controller.h"
#include "craft/players.h"

#define g_ControlPresets   RE_ARRAY(0x0052FED0, ControlPreset)

static inline void SetCommon(ControlParams* p)
{
    p->unk_00 = 1;
    p->unk_04 = 1;
    p->unk_08 = 0x10000;
    p->unk_0c = 0;
    p->unk_10 = 0;
    p->unk_14 = 1.0f;
    p->unk_18 = 0x20000;
    p->unk_1c = 0;
    p->unk_20 = 0;
    p->unk_24 = 1.0f;
    p->unk_30 = 0;
    p->joystickButtons = 0;
    p->rollButtonGain = 4.0f;
    p->sharpTurnGain = 2.0f;
    p->unk_68 = 1.0f;
    p->unk_6c = 1;
    p->unk_70 = 0.1f;
    p->unk_74 = 0.1f;
    p->unk_78 = 1.0f;
    p->unk_7c = 1.0f;
    p->unk_80 = 1.2f;
    p->unk_84 = 1.2f;
}

static inline void SetFixed(ControlParams* p, u32 a, u32 b, u32 c)
{
    SetCommon(p);
    p->unk_28 = 1;
    p->unk_2c = 1;
    p->unk_38 = 1;
    p->unk_48 = 1;
    p->unk_50 = 1;
    p->unk_58 = a;
    p->unk_5c = b;
    p->unk_60 = c;
}

void __fastcall ControlParams_SetA(ControlParams* p)
{
    SetFixed(p, 0, 0, 0);
}
RE_HOOK(0x0048E0C0, ControlParams_SetA);

void __fastcall ControlParams_SetB(ControlParams* p)
{
    SetFixed(p, 0, 0, 0);
}
RE_HOOK(0x0048E180, ControlParams_SetB);

void __fastcall ControlParams_SetC(ControlParams* p)
{
    SetFixed(p, 0, 0, 0);
}
RE_HOOK(0x0048E240, ControlParams_SetC);

void __fastcall ControlParams_SetD(ControlParams* p)
{
    SetFixed(p, 1, 0, 0);
}
RE_HOOK(0x0048E300, ControlParams_SetD);

void __fastcall ControlParams_SetE(ControlParams* p)
{
    SetFixed(p, 0, 0, 0);
}
RE_HOOK(0x0048E3C0, ControlParams_SetE);

void __fastcall ControlParams_SetF(ControlParams* p)
{
    SetFixed(p, 0, 0, 0);
}
RE_HOOK(0x0048E480, ControlParams_SetF);

void __fastcall ControlParams_SetG(ControlParams* p)
{
    SetFixed(p, 0, 1, 1);
}
RE_HOOK(0x0048E540, ControlParams_SetG);

void __fastcall ControlParams_SetH(ControlParams* p)
{
    SetFixed(p, 1, 1, 1);
}
RE_HOOK(0x0048E600, ControlParams_SetH);

void __fastcall ControlParams_SetCraft(ControlParams* p)
{
    SetFixed(p, 1, 1, 1);
}
RE_HOOK(0x0048E6C0, ControlParams_SetCraft);

void __thiscall ControlParams_SetPreset(ControlParams* p, s32 index)
{
    const ControlPreset* t = &g_ControlPresets[index];
    SetCommon(p);
    p->unk_00 = t->unk_1a;
    p->unk_04 = t->unk_1c;
    p->unk_28 = t->unk_18;
    p->unk_2c = t->unk_12;
    p->unk_50 = t->unk_22;
    p->unk_48 = t->unk_20;
    p->unk_38 = t->unk_02;
    p->unk_3c = t->unk_08;
    p->unk_40 = t->unk_0a;
    p->unk_44 = t->unk_0c;
    p->unk_58 = 0;
    p->unk_5c = 0;
    p->unk_60 = 0;
}
RE_HOOK(0x0048E780, ControlParams_SetPreset);

// The craft set, then the saved controller settings and the two options of player one's craft.
void __thiscall ControlParams_InitForCraft(ControlParams* p, u32 unused)
{
    ControlParams_SetCraft(p);
    Ctrl_LoadSettings();
    if (g_Players.craft[0] != NULL) {
        g_Players.craft[0]->statusFlags |= CRAFTST_PARTS_CENTRE;
        p->unk_64 = g_Players.craft[0]->statusFlags & CRAFTST_UNK_1000 ? 0x20000 : 0;
        p->sharpTurnGain = g_Players.craft[0]->statusFlags & CRAFTST_SLIDES ? 1.5f : 2.0f;
    }
}
RE_HOOK(0x0048E8A0, ControlParams_InitForCraft);
