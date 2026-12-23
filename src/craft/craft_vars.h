// The variables of a player craft. Only what has been looked at is named.
// ghidra: 94
#pragma once
#include "hal/hal.h"

typedef struct CraftVars {
    u8  unk_00[0x28];           /* +0x6c pointer to the variables of the craft object */
    HalVec3 mount[4];           /* +0x28 */
    f32 mountWeight[4];         /* +0x58 */
    s32 numMounts;              /* +0x68 */
    s32 unk_6c;
    f32 unk_70;
    f32 unk_74;
    f32 unk_78;
    f32 unk_7C;
    f32 unk_80;
    f32 unk_84;
    f32 unk_88;
    f32 unk_8C;
    f32 unk_90;
    f32 unk_94;
    f32 unk_98;
    f32 unk_9C;
    f32 unk_A0;
    f32 unk_A4;
    f32 unk_A8;
    f32 unk_AC;
    f32 unk_B0;
    f32 unk_B4;
    f32 unk_B8;
    f32 unk_BC;
    f32 unk_C0;
    f32 unk_C4;
    f32 unk_C8;
    f32 unk_CC;
    f32 unk_D0;
    f32 unk_D4;
    f32 unk_D8;
    f32 unk_DC;
    f32 unk_E0;
    f32 unk_E4;
    u16 unk_E8;                 /* +0xe8 */
    u16 unk_EA;
    f32 unk_EC;
    f32 unk_F0;
    f32 unk_F4;
    f32 unk_F8;
    f32 unk_FC;
    f32 unk_100;
    f32 unk_104;
    f32 unk_108;
    s32 unk_10C;                /* +0x10c */
    s32 unk_110;
    s32 unk_114;
    s32 type;                   /* +0x118 */
    void* P32 tune;                 /* +0x11c the CraftTuning_ function */
    u32 unk_120;                /* +0x120 */
} CraftVars;                    /* 0x124 */

void __fastcall CraftTuning_Unused(CraftVars* cv);
void __fastcall CraftTuning_Type1(CraftVars* cv);
void __fastcall CraftTuning_Type2(CraftVars* cv);
void __fastcall CraftTuning_Type2B(CraftVars* cv);
void __fastcall CraftTuning_Type3(CraftVars* cv);
void __fastcall CraftTuning_Type3B(CraftVars* cv);
void __fastcall CraftTuning_Type4(CraftVars* cv);
void __fastcall CraftTuning_Type5(CraftVars* cv);
void __fastcall CraftTuning_Type6(CraftVars* cv);
void __fastcall CraftTuning_Type7(CraftVars* cv);
void __fastcall CraftTuning_Type8(CraftVars* cv);
void __fastcall CraftTuning_Type9(CraftVars* cv);
void __fastcall CraftTuning_Type10(CraftVars* cv);
void __fastcall CraftTuning_Type11(CraftVars* cv);
