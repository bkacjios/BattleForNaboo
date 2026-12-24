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
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND;
    cv->accelStep = 0.8f;
    cv->coastStep = 0.8f;
    cv->brakeStep = -0.8f;
    cv->cruiseSpeed = 30.0f;
    cv->maxSpeed = 50.0f;
    cv->minSpeed = 0.0f;
    cv->maxPitch = 30.0f;
    cv->unk_7C = 50.0f;
    cv->hoverHeight = 3.0f;
    cv->unk_BC = 3.0f;
    cv->unk_A4 = 0.5f;
    cv->yawAgainstGain = 0.5f;
    cv->coastGrip = 0.01f;
    cv->minHeight = 2.0f;
    cv->nearGroundHeight = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 2.0f;
    cv->hoverDamping = -0.01f;
    cv->minPitch = -30.0f;
    cv->pitchRate = 25.0f;
    cv->pitchDeadAngle = 5.0f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 85.0f;
    cv->minRoll = -85.0f;
    cv->rollRate = 20.0f;
    cv->rollDeadAngle = 5.0f;
    cv->rollAgainstGain = 4.0f;
    cv->steepPitch = 5.0f;
    cv->yawRate = 40.0f;
    cv->deadTime = 0;
    cv->maxBank = 0.0f;
    cv->minBank = 0.0f;
    cv->bankSpeed = 0.0f;
    cv->secondaryType = SECONDARY_MISSILE;
    cv->unk_114 = 0;
    cv->maxAmmo = 6;
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00485CA0, CraftTuning_Unused);

void __fastcall CraftTuning_Stap(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_STAP;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND;
    cv->accelStep = 1.6f;
    cv->coastStep = 1.6f;
    cv->brakeStep = -1.6f;
    cv->cruiseSpeed = 30.0f;
    cv->maxSpeed = 48.0f;
    cv->minSpeed = 7.0f;
    cv->unk_7C = 48.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 3.0f;
    cv->minHeight = 2.0f;
    cv->unk_A4 = 0.5f;
    cv->yawAgainstGain = 0.5f;
    cv->pitchDeadAngle = 1.0f;
    cv->rollDeadAngle = 1.0f;
    cv->nearGroundHeight = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 4.0f;
    cv->hoverDamping = -0.0001f;
    cv->maxPitch = 20.0f;
    cv->minPitch = -15.0f;
    cv->pitchRate = 25.0f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 40.0f;
    cv->minRoll = -40.0f;
    cv->rollRate = 20.0f;
    cv->unk_BC = 3.0f;
    cv->rollAgainstGain = 1.5f;
    cv->steepPitch = 5.0f;
    cv->yawRate = 52.0f;
    cv->deadTime = 0;
    cv->maxBank = 0.0f;
    cv->minBank = 0.0f;
    cv->bankSpeed = 0.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.25f;
    cv->unk_114 = 0;
    cv->secondaryType = g_CraftUnk_52b76c[1];
    cv->maxAmmo = g_CraftUnk_52b670[1];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00485E80, CraftTuning_Stap);

void __fastcall CraftTuning_Gunboat(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_GUNBOAT;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_WATER | CRAFTST_LEVEL_GUNS;
    cv->accelStep = 1.6f;
    cv->coastStep = 1.6f;
    cv->brakeStep = -1.6f;
    cv->cruiseSpeed = 35.0f;
    cv->maxSpeed = 50.0f;
    cv->minSpeed = 0.0f;
    cv->unk_7C = 50.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 0.3f;
    cv->minHeight = 0.1f;
    cv->rollRate = 20.0f;
    cv->maxBank = 20.0f;
    cv->nearGroundHeight = 5.0f;
    cv->maxPitch = 5.0f;
    cv->pitchDeadAngle = 5.0f;
    cv->rollDeadAngle = 5.0f;
    cv->steepPitch = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 10.0f;
    cv->hoverDamping = -0.0001f;
    cv->minPitch = -5.0f;
    cv->pitchRate = 25.0f;
    cv->unk_A4 = 0.5f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 15.0f;
    cv->minRoll = -15.0f;
    cv->unk_BC = 3.0f;
    cv->rollAgainstGain = 1.5f;
    cv->yawAgainstGain = 0.5f;
    cv->yawRate = 75.0f;
    cv->deadTime = 0;
    cv->minBank = -10.0f;
    cv->bankSpeed = 50.0f;
    cv->turretLimit = 360.0f;
    cv->turretSpeed = 100.0f;
    cv->refireDelay = 0.3f;
    cv->unk_114 = 0;
    cv->secondaryType = g_CraftUnk_52b76c[5];
    cv->maxAmmo = g_CraftUnk_52b670[5];
    cv->maxShield = 368.0f;
    cv->shieldRegen = 36.8f;
}
RE_HOOK(0x004860B0, CraftTuning_Gunboat);

void __fastcall CraftTuning_Aat(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_AAT;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND;
    cv->accelStep = 1.2f;
    cv->coastStep = 1.2f;
    cv->brakeStep = -1.2f;
    cv->cruiseSpeed = 29.0f;
    cv->maxSpeed = 41.0f;
    cv->minSpeed = 0.0f;
    cv->unk_7C = 41.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->pitchDeadAngle = 5.0f;
    cv->rollDeadAngle = 5.0f;
    cv->steepPitch = 5.0f;
    cv->nearGroundHeight = 4.0f;
    cv->hoverSpring = 4.0f;
    cv->hoverHeight = 2.0f;
    cv->minHeight = 1.1f;
    cv->yawRate = 50.0f;
    cv->turretSpeed = 50.0f;
    cv->rollRate = 20.0f;
    cv->maxBank = 20.0f;
    cv->bankSpeed = 20.0f;
    cv->unk_100 = 0.2f;
    cv->hoverDamping = -0.0001f;
    cv->maxPitch = 2.0f;
    cv->minPitch = -2.0f;
    cv->pitchRate = 25.0f;
    cv->unk_A4 = 0.5f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 10.0f;
    cv->minRoll = -10.0f;
    cv->unk_BC = 3.0f;
    cv->rollAgainstGain = 1.5f;
    cv->yawAgainstGain = 0.5f;
    cv->deadTime = 0;
    cv->minBank = -20.0f;
    cv->turretLimit = 360.0f;
    cv->refireDelay = 0.35f;
    cv->unk_114 = 0;
    cv->secondaryType = g_CraftUnk_52b76c[8];
    cv->maxAmmo = g_CraftUnk_52b670[8];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x004862E0, CraftTuning_Aat);

void __fastcall CraftTuning_GianOutside(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_GIAN;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->accelStep = 1.6f;
    cv->coastStep = 1.6f;
    cv->brakeStep = -1.6f;
    cv->cruiseSpeed = 35.0f;
    cv->maxSpeed = 48.0f;
    cv->minSpeed = 8.0f;
    cv->unk_7C = 48.0f;
    cv->coastGrip = 0.09f;
    cv->throttleGrip = 0.11f;
    cv->hoverHeight = 1.8f;
    cv->minHeight = 0.4f;
    cv->maxRoll = 20.0f;
    cv->rollRate = 20.0f;
    cv->maxBank = 20.0f;
    cv->maxPitch = 5.0f;
    cv->pitchDeadAngle = 5.0f;
    cv->rollDeadAngle = 5.0f;
    cv->steepPitch = 5.0f;
    cv->nearGroundHeight = 3.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 4.0f;
    cv->hoverDamping = -0.0001f;
    cv->minPitch = -5.0f;
    cv->pitchRate = 15.0f;
    cv->unk_A4 = 0.5f;
    cv->invertedPitchGain = 0.0f;
    cv->minRoll = -20.0f;
    cv->unk_BC = 3.0f;
    cv->rollAgainstGain = 1.5f;
    cv->yawAgainstGain = 0.5f;
    cv->yawRate = 50.0f;
    cv->deadTime = 0;
    cv->minBank = -10.0f;
    cv->bankSpeed = 18.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.22f;
    cv->secondaryType = g_CraftUnk_52b76c[2];
    cv->unk_114 = 0;
    cv->maxAmmo = g_CraftUnk_52b670[2];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00486510, CraftTuning_GianOutside);

void __fastcall CraftTuning_Gian(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_GIAN;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->mountWeight[0] = 1.8f;
    cv->accelStep = 0.8f;
    cv->coastStep = 0.8f;
    cv->brakeStep = -0.8f;
    cv->cruiseSpeed = 10.0f;
    cv->maxSpeed = 17.0f;
    cv->minSpeed = 0.0f;
    cv->unk_7C = 17.0f;
    cv->coastGrip = 0.05f;
    cv->throttleGrip = 0.07f;
    cv->hoverHeight = 0.7f;
    cv->minHeight = 0.5f;
    cv->hoverSpring = 1.0f;
    cv->unk_A4 = 0.5f;
    cv->rollAgainstGain = 1.0f;
    cv->yawAgainstGain = 1.0f;
    cv->maxPitch = 5.0f;
    cv->pitchDeadAngle = 5.0f;
    cv->rollDeadAngle = 5.0f;
    cv->steepPitch = 5.0f;
    cv->nearGroundHeight = 2.0f;
    cv->unk_100 = 0.2f;
    cv->hoverDamping = -0.01f;
    cv->minPitch = -5.0f;
    cv->pitchRate = 15.0f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 20.0f;
    cv->minRoll = -20.0f;
    cv->rollRate = 15.0f;
    cv->unk_BC = 3.0f;
    cv->yawRate = 115.0f;
    cv->deadTime = 0;
    cv->maxBank = 20.0f;
    cv->minBank = -10.0f;
    cv->bankSpeed = 18.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.22f;
    cv->unk_114 = 0;
    cv->secondaryType = g_CraftUnk_52b76c[2];
    cv->maxAmmo = g_CraftUnk_52b670[2];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00486740, CraftTuning_Gian);

void __fastcall CraftTuning_Bomber(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_BOMBER;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_FLIES | CRAFTST_RELOADS;
    cv->mount[1].x = 3.0f;
    cv->mountWeight[1] = 1.0f;
    cv->mount[2].x = -3.0f;
    cv->mountWeight[2] = 1.0f;
    cv->numMounts = 3;
    cv->accelStep = 2.5f;
    cv->coastStep = 2.5f;
    cv->brakeStep = -2.5f;
    cv->cruiseSpeed = 25.0f;
    cv->maxSpeed = 40.0f;
    cv->minSpeed = 10.0f;
    cv->unk_A4 = 0.5f;
    cv->unk_7C = 40.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 3.0f;
    cv->minHeight = 2.0f;
    cv->yawAgainstGain = 0.5f;
    cv->pitchDeadAngle = 60.0f;
    cv->maxRoll = 60.0f;
    cv->nearGroundHeight = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 2.0f;
    cv->hoverDamping = -0.01f;
    cv->maxPitch = 360.0f;
    cv->minPitch = -360.0f;
    cv->pitchRate = 20.0f;
    cv->invertedPitchGain = 2.0f;
    cv->minRoll = -60.0f;
    cv->rollRate = 24.0f;
    cv->unk_BC = 3.0f;
    cv->rollDeadAngle = 1.0f;
    cv->rollAgainstGain = 1.5f;
    cv->steepPitch = 5.0f;
    cv->yawRate = 36.0f;
    cv->deadTime = 0;
    cv->maxBank = 0.0f;
    cv->minBank = 0.0f;
    cv->bankSpeed = 0.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.26f;
    cv->secondaryType = g_CraftUnk_52b76c[7];
    cv->unk_114 = 0;
    cv->maxAmmo = g_CraftUnk_52b670[7];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00486970, CraftTuning_Bomber);

void __fastcall CraftTuning_Naboo(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_NABOO;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_FLIES | CRAFTST_RECHARGES;
    cv->accelStep = 2.5f;
    cv->coastStep = 2.5f;
    cv->brakeStep = -2.5f;
    cv->cruiseSpeed = g_LevelHasRooms ? 40.0f : g_Unk_54310c ? 53.0f : 71.0f;
    cv->maxSpeed = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 89.0f : 118.0f;
    cv->minSpeed = g_LevelHasRooms ? 22.0f : g_Unk_54310c ? 30.0f : 37.5f;
    cv->unk_7C = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 89.0f : 118.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 3.0f;
    cv->minHeight = 2.0f;
    cv->nearGroundHeight = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 2.0f;
    cv->hoverDamping = -0.01f;
    cv->maxPitch = 360.0f;
    cv->minPitch = -360.0f;
    cv->pitchRate = g_LevelHasRooms ? 35.0f : 30.0f;
    cv->unk_A4 = 0.5f;
    cv->pitchDeadAngle = 60.0f;
    cv->invertedPitchGain = 2.0f;
    cv->maxRoll = 60.0f;
    cv->minRoll = -60.0f;
    cv->rollRate = 55.0f;
    cv->unk_BC = 3.0f;
    cv->rollDeadAngle = 1.0f;
    cv->rollAgainstGain = 1.5f;
    cv->yawAgainstGain = 0.5f;
    cv->steepPitch = 5.0f;
    cv->yawRate = g_LevelHasRooms ? 90.0f : 60.0f;
    cv->deadTime = 0;
    cv->maxBank = 0.0f;
    cv->minBank = 0.0f;
    cv->bankSpeed = 0.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.2f;
    cv->secondaryType = g_CraftUnk_52b76c[4];
    cv->unk_114 = 0;
    cv->maxAmmo = g_CraftUnk_52b670[4];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 1.9200001f;
}
RE_HOOK(0x00486C60, CraftTuning_Naboo);

void __fastcall CraftTuning_Royal(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_ROYAL;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_FLIES;
    cv->accelStep = 2.5f;
    cv->coastStep = 2.5f;
    cv->brakeStep = -2.5f;
    cv->cruiseSpeed = g_Unk_54310c || g_LevelHasRooms ? 50.0f : 87.5f;
    cv->maxSpeed = g_Unk_54310c || g_LevelHasRooms ? 90.0f : 144.9f;
    cv->minSpeed = g_Unk_54310c || g_LevelHasRooms ? 20.0f : 37.5f;
    cv->unk_7C = g_Unk_54310c || g_LevelHasRooms ? 90.0f : 144.9f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 3.0f;
    cv->minHeight = 2.0f;
    cv->unk_A4 = 0.5f;
    cv->yawAgainstGain = 0.5f;
    cv->pitchDeadAngle = 60.0f;
    cv->maxRoll = 60.0f;
    cv->yawRate = 60.0f;
    cv->nearGroundHeight = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 2.0f;
    cv->hoverDamping = -0.01f;
    cv->maxPitch = 360.0f;
    cv->minPitch = -360.0f;
    cv->pitchRate = 25.0f;
    cv->invertedPitchGain = 2.0f;
    cv->minRoll = -60.0f;
    cv->rollRate = 40.0f;
    cv->unk_BC = 3.0f;
    cv->rollDeadAngle = 1.0f;
    cv->rollAgainstGain = 1.5f;
    cv->steepPitch = 5.0f;
    cv->deadTime = 0;
    cv->maxBank = 0.0f;
    cv->minBank = 0.0f;
    cv->bankSpeed = 0.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.15f;
    cv->unk_114 = 0;
    cv->secondaryType = g_CraftUnk_52b76c[10];
    cv->maxAmmo = g_CraftUnk_52b670[10];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00486F20, CraftTuning_Royal);

void __fastcall CraftTuning_Infiltrator(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_INFILTRATOR;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_FLIES;
    cv->cruiseSpeed = g_LevelHasRooms ? 46.0f : g_Unk_54310c ? 58.0f : 71.0f;
    cv->maxSpeed = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 90.0f : 118.0f;
    cv->minSpeed = g_LevelHasRooms ? 26.0f : g_Unk_54310c ? 30.0f : 37.5f;
    cv->nearGroundHeight = 10.0f;
    cv->unk_7C = g_LevelHasRooms ? 83.0f : g_Unk_54310c ? 90.0f : 118.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 8.0f;
    cv->minHeight = 2.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 2.0f;
    cv->hoverDamping = -0.01f;
    cv->maxPitch = 360.0f;
    cv->minPitch = -360.0f;
    cv->pitchRate = g_LevelHasRooms ? 55.0f : 50.0f;
    cv->unk_A4 = 0.5f;
    cv->yawAgainstGain = 0.5f;
    cv->pitchDeadAngle = 60.0f;
    cv->maxRoll = 60.0f;
    cv->invertedPitchGain = 2.0f;
    cv->minRoll = -60.0f;
    cv->rollRate = 50.0f;
    cv->unk_BC = 3.0f;
    cv->rollDeadAngle = 1.0f;
    cv->rollAgainstGain = 1.5f;
    cv->steepPitch = 5.0f;
    cv->yawRate = 100.0f;
    cv->deadTime = 0;
    cv->maxBank = 0.0f;
    cv->minBank = 0.0f;
    cv->bankSpeed = 0.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.12f;
    cv->secondaryType = g_CraftUnk_52b76c[11];
    cv->unk_114 = 0;
    cv->maxAmmo = g_CraftUnk_52b670[11];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
    if (g_LevelHasRooms || g_Unk_54310c) {
        cv->accelStep = g_LevelHasRooms ? 2.5f : 3.5f;
        cv->coastStep = g_LevelHasRooms ? 2.5f : 3.5f;
        cv->brakeStep = g_LevelHasRooms ? -2.5f : -3.5f;
    }
}
RE_HOOK(0x00487190, CraftTuning_Infiltrator);

void __fastcall CraftTuning_Cruiser(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_CRUISER;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_FLIES;
    cv->accelStep = 2.5f;
    cv->coastStep = 2.5f;
    cv->brakeStep = -2.5f;
    cv->cruiseSpeed = g_LevelHasRooms ? 35.0f : 50.0f;
    cv->maxSpeed = g_LevelHasRooms ? 70.0f : 86.0f;
    cv->minSpeed = g_LevelHasRooms ? 20.0f : 30.0f;
    cv->pitchRate = 35.0f;
    cv->unk_7C = g_LevelHasRooms ? 70.0f : 86.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 3.0f;
    cv->minHeight = 2.0f;
    cv->nearGroundHeight = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 2.0f;
    cv->hoverDamping = -0.01f;
    cv->maxPitch = 360.0f;
    cv->minPitch = -360.0f;
    cv->unk_A4 = 0.5f;
    cv->pitchDeadAngle = 60.0f;
    cv->invertedPitchGain = 2.0f;
    cv->maxRoll = 60.0f;
    cv->minRoll = -60.0f;
    cv->rollRate = g_LevelHasRooms ? 55.0f : 28.0f;
    cv->unk_BC = 3.0f;
    cv->rollDeadAngle = 1.0f;
    cv->rollAgainstGain = 1.5f;
    cv->yawAgainstGain = 0.5f;
    cv->steepPitch = 5.0f;
    cv->yawRate = g_LevelHasRooms ? 90.0f : 50.0f;
    cv->deadTime = 0;
    cv->maxBank = 0.0f;
    cv->minBank = 0.0f;
    cv->bankSpeed = 0.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.2f;
    cv->secondaryType = g_CraftUnk_52b76c[6];
    cv->unk_114 = 0;
    cv->maxAmmo = g_CraftUnk_52b670[6];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00487460, CraftTuning_Cruiser);

void __fastcall CraftTuning_FlashOutside(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_FLASH;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->accelStep = 0.8f;
    cv->coastStep = 0.8f;
    cv->brakeStep = -1.6f;
    cv->cruiseSpeed = 30.0f;
    cv->maxSpeed = 60.0f;
    cv->minSpeed = 8.0f;
    cv->unk_7C = 60.0f;
    cv->coastGrip = 0.09f;
    cv->throttleGrip = 0.11f;
    cv->hoverHeight = 2.0f;
    cv->minHeight = 0.5f;
    cv->nearGroundHeight = 2.0f;
    cv->hoverSpring = 2.0f;
    cv->pitchRate = 15.0f;
    cv->unk_A4 = 0.5f;
    cv->rollRate = 15.0f;
    cv->maxBank = 15.0f;
    cv->maxPitch = 5.0f;
    cv->pitchDeadAngle = 5.0f;
    cv->rollDeadAngle = 5.0f;
    cv->steepPitch = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverDamping = -0.01f;
    cv->minPitch = -5.0f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 20.0f;
    cv->minRoll = -20.0f;
    cv->unk_BC = 3.0f;
    cv->rollAgainstGain = 1.0f;
    cv->yawAgainstGain = 1.0f;
    cv->yawRate = 50.0f;
    cv->deadTime = 0;
    cv->minBank = -5.0f;
    cv->bankSpeed = 18.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.2f;
    cv->secondaryType = g_CraftUnk_52b76c[3];
    cv->unk_114 = 0;
    cv->maxAmmo = g_CraftUnk_52b670[3];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00487700, CraftTuning_FlashOutside);

void __fastcall CraftTuning_Flash(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_FLASH;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_SLIDES;
    cv->accelStep = 1.0f;
    cv->coastStep = 0.6f;
    cv->brakeStep = -1.0f;
    cv->cruiseSpeed = 7.0f;
    cv->maxSpeed = 17.0f;
    cv->minSpeed = 0.0f;
    cv->unk_7C = 6.0f;
    cv->coastGrip = 0.05f;
    cv->throttleGrip = 0.07f;
    cv->hoverHeight = 0.5f;
    cv->minHeight = 0.3f;
    cv->unk_A4 = 0.5f;
    cv->rollAgainstGain = 1.0f;
    cv->yawAgainstGain = 1.0f;
    cv->maxPitch = 5.0f;
    cv->pitchDeadAngle = 5.0f;
    cv->rollDeadAngle = 5.0f;
    cv->steepPitch = 5.0f;
    cv->nearGroundHeight = 1.5f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 1.3f;
    cv->hoverDamping = -0.01f;
    cv->minPitch = -5.0f;
    cv->pitchRate = 10.0f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 15.0f;
    cv->minRoll = -15.0f;
    cv->rollRate = 12.0f;
    cv->unk_BC = 3.0f;
    cv->yawRate = 90.0f;
    cv->deadTime = 0;
    cv->maxBank = 15.0f;
    cv->minBank = -5.0f;
    cv->bankSpeed = 22.0f;
    cv->turretLimit = 0.0f;
    cv->turretSpeed = 0.0f;
    cv->refireDelay = 0.2f;
    cv->unk_114 = 0;
    cv->secondaryType = g_CraftUnk_52b76c[3];
    cv->maxAmmo = g_CraftUnk_52b670[3];
    cv->maxShield = 500.0f;
    cv->shieldRegen = 50.0f;
}
RE_HOOK(0x00487920, CraftTuning_Flash);

void __fastcall CraftTuning_Swamp(CraftVars* cv)
{
    CraftTuning_ResetMounts(cv);
    cv->craftType = CRAFT_SWAMP;
    cv->statusFlags = CRAFTST_BASE | CRAFTST_GROUND | CRAFTST_WATER | CRAFTST_LEVEL_GUNS;
    cv->accelStep = 1.6f;
    cv->coastStep = 1.6f;
    cv->brakeStep = -1.6f;
    cv->cruiseSpeed = 35.0f;
    cv->maxSpeed = 50.0f;
    cv->minSpeed = 0.0f;
    cv->unk_7C = 50.0f;
    cv->coastGrip = 0.01f;
    cv->throttleGrip = 0.01f;
    cv->hoverHeight = 0.6f;
    cv->minHeight = 0.1f;
    cv->yawRate = 50.0f;
    cv->bankSpeed = 50.0f;
    cv->turretSpeed = 50.0f;
    cv->nearGroundHeight = 5.0f;
    cv->maxPitch = 5.0f;
    cv->pitchDeadAngle = 5.0f;
    cv->rollDeadAngle = 5.0f;
    cv->steepPitch = 5.0f;
    cv->unk_100 = 0.2f;
    cv->hoverSpring = 4.0f;
    cv->hoverDamping = -0.0001f;
    cv->minPitch = -5.0f;
    cv->pitchRate = 25.0f;
    cv->unk_A4 = 0.5f;
    cv->invertedPitchGain = 0.0f;
    cv->maxRoll = 10.0f;
    cv->minRoll = -10.0f;
    cv->rollRate = 20.0f;
    cv->unk_BC = 3.0f;
    cv->rollAgainstGain = 1.5f;
    cv->yawAgainstGain = 0.5f;
    cv->deadTime = 0;
    cv->maxBank = 20.0f;
    cv->minBank = -10.0f;
    cv->turretLimit = 45.0f;
    cv->refireDelay = 0.2f;
    cv->unk_114 = 0;
    cv->secondaryType = g_CraftUnk_52b76c[9];
    cv->maxAmmo = g_CraftUnk_52b670[9];
    cv->maxShield = 320.0f;
    cv->shieldRegen = 32.0f;
}
RE_HOOK(0x00487B50, CraftTuning_Swamp);
