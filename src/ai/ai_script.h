// The level script commands of 0x4400F0-0x441730, called by Script_Run (0x43F420).
// A command record: +0 code, +1 size in words, +2 u16 actor id (or two bytes), +4.. arguments.
// ghidra: 122
#pragma once
#include "world/l3d.h"

// Conditions.
u8 __fastcall Script_If_Heading(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_If_Health(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_If_Config118(const u8* cmd);
u8 __fastcall Script_If_InGroup(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_If_Random(const u8* cmd);
u8 __fastcall Script_If_Lives(const u8* cmd);

// The actors a command names.
s32 __fastcall Script_CollectActors(LevelActor** out, s32 max, u32 id, LevelActor* actor);
s32 __fastcall Script_CollectObjects(ObjId* out, s32 max, u32 id, LevelActor* actor);

// Actions.
u8 __fastcall Script_SetMode48(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_SetRadius(const u8* cmd);
u8 __fastcall Script_Damage(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_Spawn(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_SetTarget(const u8* cmd, const void* a, LevelActor* actor);
u8 __fastcall Script_SendToObjects(const u8* cmd, u16 id, const void* unused, LevelActor* actor);
u8 __fastcall Script_Despawn(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_Requeue(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_SetSide(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_SetAlert(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_Fire(const u8* cmd, const void* a, LevelActor* actor);
u8 __fastcall Script_DroidekaShots(const u8* cmd, const void* a, LevelActor* actor);
u8 __fastcall Script_SetSpeed(const u8* cmd, const void* a, LevelActor* actor);
u8 __fastcall Script_SetHeight(const u8* cmd, const void* a, LevelActor* actor);
u8 __fastcall Script_SetNextPath(const u8* cmd, const void* a, LevelActor* actor);
u8 __fastcall Script_EndLevel(const u8* cmd);
u8 __fastcall Script_SetStats15(const u8* cmd);
u8 __fastcall Script_RadarAlert(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_SetActorFlag1000(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_SetFog(const u8* cmd);
u8 __fastcall Script_Cutscene(const u8* cmd);
u8 __fastcall Script_CutsceneDelayed(const u8* cmd);
u8 __fastcall Script_SetPathPos(const u8* cmd);
u8 __fastcall Script_ShowActor(const u8* cmd);
u8 __fastcall Script_SetVector(const u8* cmd);
u8 __fastcall Script_FadeBorder(const u8* cmd);
u8 __fastcall Script_ClearVector(const u8* cmd);
u8 __fastcall Script_Explosion(const u8* cmd);
u8 __fastcall Script_KeepBar(const u8* cmd);
u8 __fastcall Script_NoSky(const u8* cmd);
u8 __fastcall Script_ShowBorder(const u8* cmd);
u8 __fastcall Script_HideBorder(const u8* cmd);
u8 __fastcall Script_RestartPlayer(const u8* cmd, const void* unused, LevelActor* actor);
u8 __fastcall Script_SetShieldRegen(const u8* cmd);
u8 __fastcall Script_SetRestartPoint(const u8* cmd);
u8 __fastcall Script_ShowObjective(const u8* cmd);
u8 __fastcall Script_AddToSet(const u8* cmd);
u8 __fastcall Script_Clear_54A1A0(const u8* cmd);
