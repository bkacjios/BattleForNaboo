// The moving parts of the player craft models.
// ghidra: 97
#pragma once
#include "hal/hal.h"
#include "main/model.h"
#include "main/object.h"
#include "craft/craft_vars.h"

// A part in the model, with its pivot and resting matrix, and in the craft's instance.
typedef ModelNode CraftPart;
typedef ModelInstNode CraftNodeRef;
