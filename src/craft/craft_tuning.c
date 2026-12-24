// Flight and weapon values of the craft, one function per craft type (two types have a second variant). The craft's
// setup picks one and keeps a pointer to it in CraftVars.tune.
#include "re/hook.h"
#include "craft/craft_vars.h"
#include "craft/secondary.h"

#define g_LevelHasRooms   RE_GLOBAL(0x00542D35, u8)    // levels 1, 15, 18 and 21
#define g_Unk_54310c      RE_GLOBAL(0x0054310C, u8)
#define g_CraftUnk_52b670 RE_ARRAY(0x0052B670, u8)     // per craft type
#define g_CraftUnk_52b76c RE_ARRAY(0x0052B76C, u8)     // per craft type

// What every function sets the same way; some change the mounts afterwards.
static inline void CraftTuning_ResetMounts(CraftVars* cv)
{
    for (int i = 0; i < 4; i++) {
        cv->mount[i].x = 0.0f;
        cv->mount[i].y = 0.0f;
        cv->mount[i].z = 0.0f;
        cv->mountWeight[i] = 2.0f;
    }
    cv->numMounts = 1;
}

// The first function is not used by the game.
void __fastcall CraftTuning_Unused(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND;
    cv->unk_88 = 0.8f;
    cv->unk_8C = 0.8f;
    cv->unk_90 = -0.8f;
    cv->unk_78 = 30.0f;
    cv->unk_74 = 50.0f;
    cv->unk_70 = 0.0f;
    cv->unk_9C = 30.0f;
    cv->unk_7C = 50.0f;
    cv->unk_F4 = 3.0f;
    cv->unk_BC = 3.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_80 = 0.01f;
    cv->unk_F8 = 2.0f;
    cv->unk_FC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 2.0f;
    cv->unk_108 = -0.01f;
    cv->unk_98 = -30.0f;
    cv->unk_A0 = 25.0f;
    cv->unk_A8 = 5.0f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 85.0f;
    cv->unk_B0 = -85.0f;
    cv->unk_B8 = 20.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_C4 = 4.0f;
    cv->unk_CC = 5.0f;
    cv->unk_94 = 40.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 0.0f;
    cv->unk_D4 = 0.0f;
    cv->unk_D8 = 0.0f;
    cv->unk_110 = SECONDARY_MISSILE;
    cv->unk_114 = 0;
    cv->unk_E8 = 6;
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00485CA0, CraftTuning_Unused);

void __fastcall CraftTuning_Type1(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_STAP;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND;
    cv->unk_88 = 1.6f;
    cv->unk_8C = 1.6f;
    cv->unk_90 = -1.6f;
    cv->unk_78 = 30.0f;
    cv->unk_74 = 48.0f;
    cv->unk_70 = 7.0f;
    cv->unk_7C = 48.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 3.0f;
    cv->unk_F8 = 2.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_A8 = 1.0f;
    cv->unk_C0 = 1.0f;
    cv->unk_FC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 4.0f;
    cv->unk_108 = -0.0001f;
    cv->unk_9C = 20.0f;
    cv->unk_98 = -15.0f;
    cv->unk_A0 = 25.0f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 40.0f;
    cv->unk_B0 = -40.0f;
    cv->unk_B8 = 20.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_CC = 5.0f;
    cv->unk_94 = 52.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 0.0f;
    cv->unk_D4 = 0.0f;
    cv->unk_D8 = 0.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.25f;
    cv->unk_114 = 0;
    cv->unk_110 = g_CraftUnk_52b76c[1];
    cv->unk_E8 = g_CraftUnk_52b670[1];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00485E80, CraftTuning_Type1);

void __fastcall CraftTuning_Type5(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_GUNBOAT;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_WATER | CRAFTST_LEVEL_GUNS;
    cv->unk_88 = 1.6f;
    cv->unk_8C = 1.6f;
    cv->unk_90 = -1.6f;
    cv->unk_78 = 35.0f;
    cv->unk_74 = 50.0f;
    cv->unk_70 = 0.0f;
    cv->unk_7C = 50.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 0.3f;
    cv->unk_F8 = 0.1f;
    cv->unk_B8 = 20.0f;
    cv->unk_D0 = 20.0f;
    cv->unk_FC = 5.0f;
    cv->unk_9C = 5.0f;
    cv->unk_A8 = 5.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_CC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 10.0f;
    cv->unk_108 = -0.0001f;
    cv->unk_98 = -5.0f;
    cv->unk_A0 = 25.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 15.0f;
    cv->unk_B0 = -15.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_94 = 75.0f;
    cv->unk_10C = 0;
    cv->unk_D4 = -10.0f;
    cv->unk_D8 = 50.0f;
    cv->unk_DC = 360.0f;
    cv->unk_E0 = 100.0f;
    cv->unk_E4 = 0.3f;
    cv->unk_114 = 0;
    cv->unk_110 = g_CraftUnk_52b76c[5];
    cv->unk_E8 = g_CraftUnk_52b670[5];
    cv->unk_EC = 368.0f;
    cv->unk_F0 = 36.8f;
}
RE_HOOK(0x004860B0, CraftTuning_Type5);

void __fastcall CraftTuning_Type8(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_AAT;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND;
    cv->unk_88 = 1.2f;
    cv->unk_8C = 1.2f;
    cv->unk_90 = -1.2f;
    cv->unk_78 = 29.0f;
    cv->unk_74 = 41.0f;
    cv->unk_70 = 0.0f;
    cv->unk_7C = 41.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_A8 = 5.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_CC = 5.0f;
    cv->unk_FC = 4.0f;
    cv->unk_104 = 4.0f;
    cv->unk_F4 = 2.0f;
    cv->unk_F8 = 1.1f;
    cv->unk_94 = 50.0f;
    cv->unk_E0 = 50.0f;
    cv->unk_B8 = 20.0f;
    cv->unk_D0 = 20.0f;
    cv->unk_D8 = 20.0f;
    cv->unk_100 = 0.2f;
    cv->unk_108 = -0.0001f;
    cv->unk_9C = 2.0f;
    cv->unk_98 = -2.0f;
    cv->unk_A0 = 25.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 10.0f;
    cv->unk_B0 = -10.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_10C = 0;
    cv->unk_D4 = -20.0f;
    cv->unk_DC = 360.0f;
    cv->unk_E4 = 0.35f;
    cv->unk_114 = 0;
    cv->unk_110 = g_CraftUnk_52b76c[8];
    cv->unk_E8 = g_CraftUnk_52b670[8];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x004862E0, CraftTuning_Type8);

void __fastcall CraftTuning_Type2B(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_GIAN;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->unk_88 = 1.6f;
    cv->unk_8C = 1.6f;
    cv->unk_90 = -1.6f;
    cv->unk_78 = 35.0f;
    cv->unk_74 = 48.0f;
    cv->unk_70 = 8.0f;
    cv->unk_7C = 48.0f;
    cv->unk_80 = 0.09f;
    cv->unk_84 = 0.11f;
    cv->unk_F4 = 1.8f;
    cv->unk_F8 = 0.4f;
    cv->unk_B4 = 20.0f;
    cv->unk_B8 = 20.0f;
    cv->unk_D0 = 20.0f;
    cv->unk_9C = 5.0f;
    cv->unk_A8 = 5.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_CC = 5.0f;
    cv->unk_FC = 3.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 4.0f;
    cv->unk_108 = -0.0001f;
    cv->unk_98 = -5.0f;
    cv->unk_A0 = 15.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_AC = 0.0f;
    cv->unk_B0 = -20.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_94 = 50.0f;
    cv->unk_10C = 0;
    cv->unk_D4 = -10.0f;
    cv->unk_D8 = 18.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.22f;
    cv->unk_110 = g_CraftUnk_52b76c[2];
    cv->unk_114 = 0;
    cv->unk_E8 = g_CraftUnk_52b670[2];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00486510, CraftTuning_Type2B);

void __fastcall CraftTuning_Type2(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_GIAN;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->mountWeight[0] = 1.8f;
    cv->unk_88 = 0.8f;
    cv->unk_8C = 0.8f;
    cv->unk_90 = -0.8f;
    cv->unk_78 = 10.0f;
    cv->unk_74 = 17.0f;
    cv->unk_70 = 0.0f;
    cv->unk_7C = 17.0f;
    cv->unk_80 = 0.05f;
    cv->unk_84 = 0.07f;
    cv->unk_F4 = 0.7f;
    cv->unk_F8 = 0.5f;
    cv->unk_104 = 1.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_C4 = 1.0f;
    cv->unk_C8 = 1.0f;
    cv->unk_9C = 5.0f;
    cv->unk_A8 = 5.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_CC = 5.0f;
    cv->unk_FC = 2.0f;
    cv->unk_100 = 0.2f;
    cv->unk_108 = -0.01f;
    cv->unk_98 = -5.0f;
    cv->unk_A0 = 15.0f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 20.0f;
    cv->unk_B0 = -20.0f;
    cv->unk_B8 = 15.0f;
    cv->unk_BC = 3.0f;
    cv->unk_94 = 115.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 20.0f;
    cv->unk_D4 = -10.0f;
    cv->unk_D8 = 18.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.22f;
    cv->unk_114 = 0;
    cv->unk_110 = g_CraftUnk_52b76c[2];
    cv->unk_E8 = g_CraftUnk_52b670[2];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00486740, CraftTuning_Type2);

void __fastcall CraftTuning_Type7(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_BOMBER;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_FLIES | CRAFTST_RELOADS;
    cv->mount[1].x = 3.0f;
    cv->mountWeight[1] = 1.0f;
    cv->mount[2].x = -3.0f;
    cv->mountWeight[2] = 1.0f;
    cv->numMounts = 3;
    cv->unk_88 = 2.5f;
    cv->unk_8C = 2.5f;
    cv->unk_90 = -2.5f;
    cv->unk_78 = 25.0f;
    cv->unk_74 = 40.0f;
    cv->unk_70 = 10.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_7C = 40.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 3.0f;
    cv->unk_F8 = 2.0f;
    cv->unk_C8 = 0.5f;
    cv->unk_A8 = 60.0f;
    cv->unk_B4 = 60.0f;
    cv->unk_FC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 2.0f;
    cv->unk_108 = -0.01f;
    cv->unk_9C = 360.0f;
    cv->unk_98 = -360.0f;
    cv->unk_A0 = 20.0f;
    cv->unk_AC = 2.0f;
    cv->unk_B0 = -60.0f;
    cv->unk_B8 = 24.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C0 = 1.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_CC = 5.0f;
    cv->unk_94 = 36.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 0.0f;
    cv->unk_D4 = 0.0f;
    cv->unk_D8 = 0.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.26f;
    cv->unk_110 = g_CraftUnk_52b76c[7];
    cv->unk_114 = 0;
    cv->unk_E8 = g_CraftUnk_52b670[7];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00486970, CraftTuning_Type7);

void __fastcall CraftTuning_Type4(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_NABOO;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_FLIES | CRAFTST_RECHARGES;
    cv->unk_88 = 2.5f;
    cv->unk_8C = 2.5f;
    cv->unk_90 = -2.5f;
    cv->unk_78 = g_LevelHasRooms ? 40.0f : g_Unk_54310c ? 53.0f : 71.0f;
    cv->unk_74 = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 89.0f : 118.0f;
    cv->unk_70 = g_LevelHasRooms ? 22.0f : g_Unk_54310c ? 30.0f : 37.5f;
    cv->unk_7C = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 89.0f : 118.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 3.0f;
    cv->unk_F8 = 2.0f;
    cv->unk_FC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 2.0f;
    cv->unk_108 = -0.01f;
    cv->unk_9C = 360.0f;
    cv->unk_98 = -360.0f;
    cv->unk_A0 = g_LevelHasRooms ? 35.0f : 30.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_A8 = 60.0f;
    cv->unk_AC = 2.0f;
    cv->unk_B4 = 60.0f;
    cv->unk_B0 = -60.0f;
    cv->unk_B8 = 55.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C0 = 1.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_CC = 5.0f;
    cv->unk_94 = g_LevelHasRooms ? 90.0f : 60.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 0.0f;
    cv->unk_D4 = 0.0f;
    cv->unk_D8 = 0.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.2f;
    cv->unk_110 = g_CraftUnk_52b76c[4];
    cv->unk_114 = 0;
    cv->unk_E8 = g_CraftUnk_52b670[4];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 1.9200001f;
}
RE_HOOK(0x00486C60, CraftTuning_Type4);

void __fastcall CraftTuning_Type10(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_ROYAL;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_FLIES;
    cv->unk_88 = 2.5f;
    cv->unk_8C = 2.5f;
    cv->unk_90 = -2.5f;
    cv->unk_78 = g_Unk_54310c || g_LevelHasRooms ? 50.0f : 87.5f;
    cv->unk_74 = g_Unk_54310c || g_LevelHasRooms ? 90.0f : 144.9f;
    cv->unk_70 = g_Unk_54310c || g_LevelHasRooms ? 20.0f : 37.5f;
    cv->unk_7C = g_Unk_54310c || g_LevelHasRooms ? 90.0f : 144.9f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 3.0f;
    cv->unk_F8 = 2.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_A8 = 60.0f;
    cv->unk_B4 = 60.0f;
    cv->unk_94 = 60.0f;
    cv->unk_FC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 2.0f;
    cv->unk_108 = -0.01f;
    cv->unk_9C = 360.0f;
    cv->unk_98 = -360.0f;
    cv->unk_A0 = 25.0f;
    cv->unk_AC = 2.0f;
    cv->unk_B0 = -60.0f;
    cv->unk_B8 = 40.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C0 = 1.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_CC = 5.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 0.0f;
    cv->unk_D4 = 0.0f;
    cv->unk_D8 = 0.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.15f;
    cv->unk_114 = 0;
    cv->unk_110 = g_CraftUnk_52b76c[10];
    cv->unk_E8 = g_CraftUnk_52b670[10];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00486F20, CraftTuning_Type10);

void __fastcall CraftTuning_Type11(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_INFILTRATOR;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_FLIES;
    cv->unk_78 = g_LevelHasRooms ? 46.0f : g_Unk_54310c ? 58.0f : 71.0f;
    cv->unk_74 = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 90.0f : 118.0f;
    cv->unk_70 = g_LevelHasRooms ? 26.0f : g_Unk_54310c ? 30.0f : 37.5f;
    cv->unk_FC = 10.0f;
    cv->unk_7C = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 90.0f : 118.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 8.0f;
    cv->unk_F8 = 2.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 2.0f;
    cv->unk_108 = -0.01f;
    cv->unk_9C = 360.0f;
    cv->unk_98 = -360.0f;
    cv->unk_A0 = g_LevelHasRooms ? 55.0f : 50.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_A8 = 60.0f;
    cv->unk_B4 = 60.0f;
    cv->unk_AC = 2.0f;
    cv->unk_B0 = -60.0f;
    cv->unk_B8 = 50.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C0 = 1.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_CC = 5.0f;
    cv->unk_94 = 100.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 0.0f;
    cv->unk_D4 = 0.0f;
    cv->unk_D8 = 0.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.12f;
    cv->unk_110 = g_CraftUnk_52b76c[11];
    cv->unk_114 = 0;
    cv->unk_E8 = g_CraftUnk_52b670[11];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
    if (g_LevelHasRooms || g_Unk_54310c) {
        cv->unk_88 = g_LevelHasRooms ? 2.5f : 3.5f;
        cv->unk_8C = g_LevelHasRooms ? 2.5f : 3.5f;
        cv->unk_90 = g_LevelHasRooms ? -2.5f : -3.5f;
    }
}
RE_HOOK(0x00487190, CraftTuning_Type11);

void __fastcall CraftTuning_Type6(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_CRUISER;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_FLIES;
    cv->unk_88 = 2.5f;
    cv->unk_8C = 2.5f;
    cv->unk_90 = -2.5f;
    cv->unk_78 = g_LevelHasRooms ? 35.0f : 50.0f;
    cv->unk_74 = g_LevelHasRooms ? 70.0f : 86.0f;
    cv->unk_70 = g_LevelHasRooms ? 20.0f : 30.0f;
    cv->unk_A0 = 35.0f;
    cv->unk_7C = g_LevelHasRooms ? 70.0f : 86.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 3.0f;
    cv->unk_F8 = 2.0f;
    cv->unk_FC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 2.0f;
    cv->unk_108 = -0.01f;
    cv->unk_9C = 360.0f;
    cv->unk_98 = -360.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_A8 = 60.0f;
    cv->unk_AC = 2.0f;
    cv->unk_B4 = 60.0f;
    cv->unk_B0 = -60.0f;
    cv->unk_B8 = g_LevelHasRooms ? 55.0f : 28.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C0 = 1.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_CC = 5.0f;
    cv->unk_94 = g_LevelHasRooms ? 90.0f : 50.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 0.0f;
    cv->unk_D4 = 0.0f;
    cv->unk_D8 = 0.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.2f;
    cv->unk_110 = g_CraftUnk_52b76c[6];
    cv->unk_114 = 0;
    cv->unk_E8 = g_CraftUnk_52b670[6];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00487460, CraftTuning_Type6);

void __fastcall CraftTuning_Type3B(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_FLASH;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->unk_88 = 0.8f;
    cv->unk_8C = 0.8f;
    cv->unk_90 = -1.6f;
    cv->unk_78 = 30.0f;
    cv->unk_74 = 60.0f;
    cv->unk_70 = 8.0f;
    cv->unk_7C = 60.0f;
    cv->unk_80 = 0.09f;
    cv->unk_84 = 0.11f;
    cv->unk_F4 = 2.0f;
    cv->unk_F8 = 0.5f;
    cv->unk_FC = 2.0f;
    cv->unk_104 = 2.0f;
    cv->unk_A0 = 15.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_B8 = 15.0f;
    cv->unk_D0 = 15.0f;
    cv->unk_9C = 5.0f;
    cv->unk_A8 = 5.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_CC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_108 = -0.01f;
    cv->unk_98 = -5.0f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 20.0f;
    cv->unk_B0 = -20.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C4 = 1.0f;
    cv->unk_C8 = 1.0f;
    cv->unk_94 = 50.0f;
    cv->unk_10C = 0;
    cv->unk_D4 = -5.0f;
    cv->unk_D8 = 18.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.2f;
    cv->unk_110 = g_CraftUnk_52b76c[3];
    cv->unk_114 = 0;
    cv->unk_E8 = g_CraftUnk_52b670[3];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00487700, CraftTuning_Type3B);

void __fastcall CraftTuning_Type3(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_FLASH;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->unk_88 = 1.0f;
    cv->unk_8C = 0.6f;
    cv->unk_90 = -1.0f;
    cv->unk_78 = 7.0f;
    cv->unk_74 = 17.0f;
    cv->unk_70 = 0.0f;
    cv->unk_7C = 6.0f;
    cv->unk_80 = 0.05f;
    cv->unk_84 = 0.07f;
    cv->unk_F4 = 0.5f;
    cv->unk_F8 = 0.3f;
    cv->unk_A4 = 0.5f;
    cv->unk_C4 = 1.0f;
    cv->unk_C8 = 1.0f;
    cv->unk_9C = 5.0f;
    cv->unk_A8 = 5.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_CC = 5.0f;
    cv->unk_FC = 1.5f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 1.3f;
    cv->unk_108 = -0.01f;
    cv->unk_98 = -5.0f;
    cv->unk_A0 = 10.0f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 15.0f;
    cv->unk_B0 = -15.0f;
    cv->unk_B8 = 12.0f;
    cv->unk_BC = 3.0f;
    cv->unk_94 = 90.0f;
    cv->unk_10C = 0;
    cv->unk_D0 = 15.0f;
    cv->unk_D4 = -5.0f;
    cv->unk_D8 = 22.0f;
    cv->unk_DC = 0.0f;
    cv->unk_E0 = 0.0f;
    cv->unk_E4 = 0.2f;
    cv->unk_114 = 0;
    cv->unk_110 = g_CraftUnk_52b76c[3];
    cv->unk_E8 = g_CraftUnk_52b670[3];
    cv->unk_EC = 500.0f;
    cv->unk_F0 = 50.0f;
}
RE_HOOK(0x00487920, CraftTuning_Type3);

void __fastcall CraftTuning_Type9(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->type = CRAFT_SWAMP;
    cv->unk_120 = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_WATER | CRAFTST_LEVEL_GUNS;
    cv->unk_88 = 1.6f;
    cv->unk_8C = 1.6f;
    cv->unk_90 = -1.6f;
    cv->unk_78 = 35.0f;
    cv->unk_74 = 50.0f;
    cv->unk_70 = 0.0f;
    cv->unk_7C = 50.0f;
    cv->unk_80 = 0.01f;
    cv->unk_84 = 0.01f;
    cv->unk_F4 = 0.6f;
    cv->unk_F8 = 0.1f;
    cv->unk_94 = 50.0f;
    cv->unk_D8 = 50.0f;
    cv->unk_E0 = 50.0f;
    cv->unk_FC = 5.0f;
    cv->unk_9C = 5.0f;
    cv->unk_A8 = 5.0f;
    cv->unk_C0 = 5.0f;
    cv->unk_CC = 5.0f;
    cv->unk_100 = 0.2f;
    cv->unk_104 = 4.0f;
    cv->unk_108 = -0.0001f;
    cv->unk_98 = -5.0f;
    cv->unk_A0 = 25.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_AC = 0.0f;
    cv->unk_B4 = 10.0f;
    cv->unk_B0 = -10.0f;
    cv->unk_B8 = 20.0f;
    cv->unk_BC = 3.0f;
    cv->unk_C4 = 1.5f;
    cv->unk_C8 = 0.5f;
    cv->unk_10C = 0;
    cv->unk_D0 = 20.0f;
    cv->unk_D4 = -10.0f;
    cv->unk_DC = 45.0f;
    cv->unk_E4 = 0.2f;
    cv->unk_114 = 0;
    cv->unk_110 = g_CraftUnk_52b76c[9];
    cv->unk_E8 = g_CraftUnk_52b670[9];
    cv->unk_EC = 320.0f;
    cv->unk_F0 = 32.0f;
}
RE_HOOK(0x00487B50, CraftTuning_Type9);
