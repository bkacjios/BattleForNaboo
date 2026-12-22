// The transform of a model node posed by hand: the node's pivot, scale, rotation and offset with angles added.
// ghidra: 132
#pragma once
#include "main/model.h"

void __fastcall ModelNode_Matrix(HalMatrix* m, const ModelNode* def, const HalVec3* offset, f32 rx, f32 ry, f32 rz);
void __fastcall ModelNode_WorldMatrix(HalMatrix* out, const ModelInstNode* node);
void __fastcall ModelNode_Point(HalVec3* out, const ModelInstNode* node, const ModelNode* def);
