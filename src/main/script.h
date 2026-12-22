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

u8 __fastcall Script_Run(ScriptBlock* block, u8 keepActive, u32 arg, LevelActor* actor);
