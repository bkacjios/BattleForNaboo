// Puffs: round sprites of smoke or spray that grow and fade, loose or carried by an object.
#include "re/hook.h"
#include "main/death.h"
#include "main/frame.h"
#include "main/model.h"
#include "main/particle.h"
#include "main/random.h"

#define g_FadingList        RE_GLOBAL(0x005430D0, ObjId)
#define g_PuffFrame         RE_GLOBAL(0x0054CE14, u16)

typedef struct VapourMem {
    struct VapourMem* P32 next;           // +00 in FxView.sprites
    s16 x, y, z;                    // +04 from the camera, sixteenths
    u16 unk_0a;
    u16 flags;                      // +0c
    u16 image;                      // +0e
    u8 unk_10[0xc];
    f32 width, height;              // +1c
    u8 unk_24[4];
    u8 color[4];                    // +28
    HalVec3 pos;                    // +2c
    f32 age;                        // +38
    f32 alpha;                      // +3c
    f32 grow;                       // +40
    f32 gravity;                    // +44
    HalVec3 velocity;               // +48
    HalVec3 moved;                  // +54
    HalVec3 local;                  // +60 in the owner's frame
    ObjId owner;                    // +6c
} VapourMem;
_Static_assert(__builtin_offsetof(VapourMem, owner) == 0x6c, "VapourMem");

ObjId __fastcall Vapour_Spawn(const HalVec3* pos, const u32* color, f32 size, f32 gravity, f32 grow, ObjId owner,
                            const HalVec3* velocity)
{
    VapourParams params = { *color, size, grow, gravity, pos, owner, velocity };
    return Obj_Create((void*)RE_CODE(0x00401663), &params, 1, 10);
}
RE_HOOK(0x004EDDE0, Vapour_Spawn);

static void Update(GameObj* obj, VapourMem* m, f32 dt)
{
    m->age = m->age + dt;
    m->alpha = hal_Rounded((f32)((long double)m->alpha - (long double)dt * 512.0f));
    m->width = (f32)((long double)m->grow * dt + m->width);
    m->height = (f32)((long double)m->grow * dt + m->height);
    m->pos.y = (f32)((long double)m->pos.y - (long double)m->gravity * dt);
    if (!(m->alpha > 0.0f)) {
        Obj_Delete(obj->id);
        return;
    }
    m->color[3] = (u8)(s32)m->alpha;
    if (m->owner == 0xFFFF)
        return;
    const ObjFrame* frame = Obj_GetFrame(m->owner);
    if (frame == NULL) {
        Obj_Delete(obj->id);
        return;
    }
    HalMatrix matrix;
    Frame_ToMatrix(&matrix, frame, 1.0f);
    hal_MtxTransformPoint(&matrix, &m->local, &m->pos);
    m->velocity.y = hal_Rounded((f32)((long double)m->velocity.y - (long double)m->gravity * dt));
    m->moved.x = hal_Rounded((f32)((long double)m->velocity.x * dt + m->moved.x));
    m->moved.y = hal_Rounded((f32)((long double)dt * m->velocity.y + m->moved.y));
    m->moved.z = hal_Rounded((f32)((long double)m->velocity.z * dt + m->moved.z));
    m->pos.x = m->moved.x + m->pos.x;
    m->pos.y = m->pos.y + m->moved.y;
    m->pos.z = m->pos.z + m->moved.z;
}

s32 __fastcall Vapour_Handler(GameObj* obj, s32 msg, void* data)
{
    VapourMem* m = obj->mem;
    if ((u16)msg == 1) {
        const VapourParams* p = data;
        m->flags = 0x300;
        m->flags |= Random_Next() & 0x1C00;
        *(u32*)m->color = p->color;
        m->alpha = (f32)(s32)((const u8*)p)[3];
        m->image = g_PuffFrame;
        f32 size = (f32)(((long double)Random_Float() + 2.5f) * p->size);
        m->height = size;
        m->width = size;
        m->pos = *p->pos;
        m->age = 0.0f;
        m->grow = p->grow;
        m->gravity = p->gravity;
        m->owner = p->owner;
        if (p->velocity != NULL)
            m->velocity = *p->velocity;
        else
            m->velocity = (HalVec3){ 0.0f, 0.0f, 0.0f };
        if (m->owner != 0xFFFF) {
            HalMatrix matrix, inverse;
            Frame_ToMatrix(&matrix, Obj_GetFrame(m->owner), 1.0f);
            hal_MtxInverse(&inverse, &matrix);
            hal_MtxTransformPoint(&inverse, &m->pos, &m->local);
            m->moved = (HalVec3){ 0.0f, 0.0f, 0.0f };
        }
        List_Insert(g_FadingList, obj);
    } else if ((u16)msg == 3) {
        Update(obj, m, *(const f32*)data);
    } else if ((u16)msg == 4) {
        ModelView* views = data;
        if (Model_SphereVisibleViews(views, &m->pos, 1.0f)) {
            const HalVec3* camera = &views->camera->pos;
            m->x = (s16)(s32)(((long double)m->pos.x - camera->x) * 16.0f);
            m->y = (s16)(s32)(((long double)m->pos.y - camera->y) * 16.0f);
            m->z = (s16)(s32)(((long double)m->pos.z - camera->z) * 16.0f);
            VapourMem* P32* head = (VapourMem* P32*)&((FxView*)views)->sprites;
            m->next = *head;
            *head = m;
        }
    }
    return 1;
}
RE_HOOK(0x004EDA80, Vapour_Handler);
