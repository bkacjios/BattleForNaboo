// Level scripts: blocks of conditions and commands, checked every frame (the level's) or run on an event (an actor's).
// ghidra: 76
#pragma once
#include "world/l3d.h"

typedef struct ScriptBlock {
    u8  active;                 // +0x00 the conditions are only tested while this is set
    u8  numConditions;          // +0x01
    u8  numCommands;            // +0x02 both 0: the end
    u8  size;                   // +0x03 words after the header
} ScriptBlock;                  // then the conditions and commands: {code, size in words, ...}

// How a condition compares a counter with its number (Script_If_Counter; also of the marks on the radar)
enum { CMP_EQ, CMP_NE, CMP_LT, CMP_LE, CMP_GT, CMP_GE };

u8 __fastcall Script_Run(ScriptBlock* block, u8 keepActive, const void* arg, LevelActor* actor);
