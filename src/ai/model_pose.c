// The transform of a model node posed by hand, and a node's matrix and point in the world.
#include "ai/model_pose.h"
#include "re/hook.h"
#include "hal/hal.h"

// The node's matrix from the parts its flags name, turned by the angles that are not 0 and moved by the offset.
void __fastcall ModelNode_Matrix(HalMatrix* m, const ModelNode* def, const HalVec3* offset, f32 rx, f32 ry, f32 rz)
{
    hal_MtxIdentity(m);
    if (def->flags & 1)
        hal_MtxAddTranslation(m, -def->pivot.x, -def->pivot.y, -def->pivot.z);
    if (def->flags & 2)
        hal_MtxPreScale(m, def->scale.x, def->scale.y, def->scale.z);
    if (def->flags & 4)
        hal_MtxMulQuat(m, &def->rot);
    if (rx < 0.0f || rx > 0.0f)
        hal_MtxRotateX(m, rx);
    if (ry < 0.0f || ry > 0.0f)
        hal_MtxRotateY(m, ry);
    if (rz < 0.0f || rz > 0.0f)
        hal_MtxRotateZ(m, rz);
    if (offset != NULL)
        hal_MtxAddTranslation(m, offset->x, offset->y, offset->z);
    switch (def->flags & 9) {
    case 1:
        hal_MtxAddTranslation(m, def->pivot.x, def->pivot.y, def->pivot.z);
        break;
    case 8:
        hal_MtxAddTranslation(m, def->offset.x, def->offset.y, def->offset.z);
        break;
    case 9:
        hal_MtxAddTranslation(m, (f32)((long double)def->offset.x + def->pivot.x),
                              (f32)((long double)def->offset.y + def->pivot.y),
                              (f32)((long double)def->offset.z + def->pivot.z));
        break;
    }
}
RE_HOOK(0x00468310, ModelNode_Matrix);

// The same as Model_GetNodeMatrix (0x4332B0), a second copy in the program.
void __fastcall ModelNode_WorldMatrix(HalMatrix* out, const ModelInstNode* node)
{
    Model_GetNodeMatrix(out, node);
}
RE_HOOK(0x004684A0, ModelNode_WorldMatrix);

// Where the node's pivot is in the world.
void __fastcall ModelNode_Point(HalVec3* out, const ModelInstNode* node, const ModelNode* def)
{
    Model_GetNodePivot(out, node, def);
}
RE_HOOK(0x00468530, ModelNode_Point);
