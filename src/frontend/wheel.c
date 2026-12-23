// The wheel of letters that the pages with a name to type turn: a drum of 29 quads, one for each letter.
#include <math.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "frontend/fonts.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/wheel.h"

RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x0040CF00, void, __fastcall, hal_UncacheObject, (HalObject* object));

enum { LETTERS = 29 };

typedef struct WheelPoly {
    u32 type;                   // +0x00
    u32 mode;
    u32 texture;                // +0x08 material << 16
    u16 vertex[4];              // +0x0c
    u16 uv[4][2];               // +0x14
    u32 colour[4];              // +0x24
    u16 normal;                 // +0x34
    u16 unk_36;
} WheelPoly;
_Static_assert(sizeof(WheelPoly) == 0x38, "WheelPoly");

// Everything of the wheel in one block: two nodes with one object each, the front and the back of the letters.
typedef struct Wheel {
    HalNode     node[2];                // +0x000
    HalNodeData data[2];                // +0x020
    HalObject   object[2];              // +0x088
    HalMesh     mesh[2];                // +0x128
    WheelPoly   poly[2][LETTERS];       // +0x148
    s16         vertex[LETTERS * 4][4]; // +0xdf8 in 1/256
    HalVec3     normal[LETTERS];        // +0x1198
    f32         speed;                  // +0x12f4 degrees a second
    f32         angle;                  // +0x12f8
    f32         pulse;                  // +0x12fc time of the chosen letter's swelling
    f32         x, y, tilt, scale;      // +0x1300
    u8          letter;                 // +0x1310 the one at the front, 0xff: none yet
    u8          unk_1311[3];
} Wheel;
_Static_assert(sizeof(Wheel) == 0x1314, "Wheel");

RE_VAR(0x00556EE0, Wheel* P32, g_Wheel);
RE_VAR_DEF(0x00556EE0, 4, Wheel* P32, g_Wheel);
#define g_WheelLightDir     RE_GLOBAL(0x00531300, HalVec3)
#define g_WheelLight        RE_GLOBAL(0x00531330, HalLight)
#define g_Alphabet          RE_GLOBAL(0x00531374, const char* P32)
RE_VAR(0x00555FE0, Font* P32[3], g_Fonts);
#define g_BackColour        RE_GLOBAL(0x0052BD5C, u32)
#define g_CreditsColour       RE_GLOBAL(0x0052BD7C, u32)
#define g_Time              RE_GLOBAL(0x00543040, f32)

enum { HUD_FONT = 1 };

// Makes the four vertices and the normal of a letter's quad, its height times scale.
void __fastcall Wheel_PlaceLetter(u8 letter, f32 scale)
{
    Wheel* w = g_Wheel;
    const f32 angle = hal_Rounded((long double)letter * 0.21666157f - 0.108330786f);
    const f32 width = (f32)Font_GetAdvance(g_Fonts[HUD_FONT], (u8)g_Alphabet[letter]);
    const f32 cx = hal_Rounded(cosl(angle) * 2.5f);
    const f32 cz = hal_Rounded(sinl(angle) * 2.5f);
    HalVec3 out = { cx, 0.0f, cz };
    HalVec3 side;
    const HalVec3 up = { 0.0f, 1.0f, 0.0f };
    hal_VecNormalize(&out);
    hal_VecCross(&side, &out, &up);
    const long double half = (long double)width * 0.0125f * 0.8f;
    side.x = hal_Rounded(half * side.x);
    side.y = hal_Rounded(half * side.y);
    side.z = hal_Rounded(half * side.z);

    s16 (*v)[4] = &w->vertex[letter * 4];
    for (s32 row = 0; row < 2; row++) {
        const s16 y = (s16)(s32)(((long double)row - 0.5f) * scale * 0.5f * 256.0f);
        for (s32 column = 0; column < 2; column++, v++) {
            const long double sign = column == 0 ? -1.0f : 1.0f;
            (*v)[0] = (s16)(s32)((sign * side.x * scale + cx) * 256.0f);
            (*v)[1] = y;
            (*v)[2] = (s16)(s32)((sign * side.z * scale + cz) * 256.0f);
        }
    }
    w->normal[letter].x = -cx;
    w->normal[letter].y = 0.0f;
    w->normal[letter].z = -cz;
    hal_VecNormalize(&w->normal[letter]);
}
RE_HOOK(0x004C38C0, Wheel_PlaceLetter);

void __stdcall Wheel_SetPlace(f32 x, f32 y, f32 tilt, f32 scale)
{
    g_Wheel->x = x;
    g_Wheel->y = y;
    g_Wheel->angle = 86.89969635f;
    g_Wheel->speed = 0.0f;
    g_Wheel->tilt = tilt;
    g_Wheel->scale = scale;
}
RE_HOOK(0x004C3B30, Wheel_SetPlace);

static void Quad(WheelPoly* p, u32 texture, u16 v0, u16 v1, u16 v2, u16 v3, u32 colour, u16 normal)
{
    p->texture = texture;
    p->vertex[0] = v0;
    p->vertex[1] = v1;
    p->vertex[2] = v2;
    p->vertex[3] = v3;
    p->normal = normal;
    for (u32 i = 0; i < 4; i++)
        p->colour[i] = colour;
}

void __stdcall Wheel_Create(f32 x, f32 y, f32 tilt, f32 scale)
{
    Wheel* w = gsys_malloc(sizeof(Wheel), 0);
    g_Wheel = w;
    memset(w, 0, sizeof(Wheel));
    hal_MtxIdentity(&w->data[0].local);
    hal_MtxIdentity(&w->data[1].local);
    for (u32 i = 0; i < 2; i++) {
        w->node[i].data = &w->data[i];
        w->data[i].objects = &w->object[i];
        HalObject* obj = &w->object[i];
        obj->prims = &w->mesh[i];
        obj->verts = w->vertex;
        obj->numVerts = LETTERS * 4;
        obj->numNormals = LETTERS;
        w->mesh[i].polys = (u32*)w->poly[i];
        w->mesh[i].numPolys = LETTERS;
    }
    w->object[0].normals = w->normal;     // only the front is lit
    w->object[0].lights = &g_WheelLight;
    w->object[0].flags = 0x06C60102;
    w->object[1].flags = 0x06D60000;

    for (u32 i = 0; i < LETTERS; i++) {
        WheelPoly* front = &w->poly[0][i];
        WheelPoly* back = &w->poly[1][i];
        front->type = back->type = 0x5E;
        front->mode = back->mode = 0x0E0C9345;
        const u32 texture = (u32)Font_GetMaterial(g_Fonts[HUD_FONT], (u8)g_Alphabet[i]) << 16;
        const u16 v = (u16)(i * 4);
        Quad(front, texture, v, v + 2, v + 3, v + 1, g_CreditsColour, (u16)i);
        Quad(back, texture, v, v + 1, v + 3, v + 2, g_BackColour, (u16)i);
        front->uv[1][1] = front->uv[2][0] = front->uv[2][1] = front->uv[3][0] = 0x1000;
        back->uv[1][0] = back->uv[2][0] = back->uv[2][1] = back->uv[3][1] = 0x1000;
        Wheel_PlaceLetter((u8)i, 1.0f);
    }
    Wheel_SetPlace(x, y, tilt, scale);
    hal_ClearObjectViewFlags(&w->object[0]);
    hal_ClearObjectViewFlags(&w->object[1]);
    hal_CompileObject(&w->object[0]);
    hal_CompileObject(&w->object[1]);
}
RE_HOOK(0x004C3570, Wheel_Create);

void __cdecl Wheel_Free(void)
{
    hal_UncacheObject(&g_Wheel->object[1]);
    hal_UncacheObject(&g_Wheel->object[0]);
    gsys_free(g_Wheel);
}
RE_HOOK(0x004C3880, Wheel_Free);

// Below 1 the wheel is drawn with this opacity.
void __stdcall Wheel_SetAlpha(f32 alpha)
{
    Wheel* w = g_Wheel;
    if (alpha < 1.0f) {
        const u8 a = (u8)(s32)((long double)alpha * 255.0f);
        for (u32 i = 0; i < 2; i++) {
            HalObject* obj = &w->object[i];
            obj->renderFlags |= 0x11;
            u8* colour = (u8*)&obj->unk_14;
            colour[0] = colour[1] = colour[2] = 0xFF;
            colour[3] = a;
        }
    } else {
        for (u32 i = 0; i < 2; i++)
            w->object[i].renderFlags &= ~0x11u;
    }
}
RE_HOOK(0x004C4080, Wheel_SetAlpha);

// Turns the wheel by the input, or lets it come to rest on a letter, and draws it. Returns the letter at the front.
u8 __fastcall Wheel_Update(u8 input, u8 pulse, f32 visibility)
{
    Wheel* w = g_Wheel;
    u8 pushed = 0;
    if (input) {
        if (Input_ReadDevices(0) & 0x400100) {
            const long double speed = (long double)w->speed + 7.5f;
            w->speed = hal_Rounded(speed);
            if (speed > 150.0f)
                w->speed = 150.0f;
            pushed = 1;
        } else if (Input_ReadDevices(0) & 0x800200) {
            const long double speed = (long double)w->speed - 7.5f;
            w->speed = hal_Rounded(speed);
            if (speed < -150.0f)
                w->speed = -150.0f;
            pushed = 1;
        }
    }
    if (!pushed && w->speed != 0.0f) {
        if (w->speed < 0.0f) {
            const long double speed = fabsl(w->speed) * 0.19999999552965164 + w->speed;
            w->speed = hal_Rounded(speed);
            if (speed > -20.0f)
                w->speed = -20.0f;
        } else if (w->speed > 0.0f) {
            const long double speed = w->speed - fabsl(w->speed) * 0.19999999552965164;
            w->speed = hal_Rounded(speed);
            if (speed < 20.0f)
                w->speed = 20.0f;
        }
        const long double target = (long double)w->angle - fmod((double)w->angle, 12.413793103448276) + 10.0;
        if (fabsl(w->speed) < 25.0) {
            const long double off = w->angle < target ? target - w->angle : w->angle - target;
            if (off < 0.5f) {
                w->angle = hal_Rounded(target);
                w->speed = 0.0f;
            }
        }
    }

    const long double angle = (long double)g_MenuDelta * w->speed + w->angle;
    w->angle = hal_Rounded(angle);
    if (angle < 0.0f)
        w->angle = hal_Rounded(angle + 360.0f);
    if (!(w->angle < 360.0f))
        w->angle = hal_Rounded((long double)w->angle - 360.0f);

    if (visibility > 0.05f) {
        HalMatrix* m = &w->data[0].local;
        const f32 size = hal_Rounded((long double)visibility * w->scale);
        hal_MtxSetScale(m, size, size, size);
        hal_MtxRotateY(m, (f32)((1.0f - (long double)visibility) * 69.69f + w->angle));
        hal_MtxRotateX(m, w->tilt);
        hal_MtxAddTranslation(m, w->x, w->y, 2.41421008f);
        hal_MemCopy(&w->data[1].local, m, sizeof *m);

        // the light goes round with the time
        HalMatrix turn;
        HalVec3 v = { 1.0f, 0.0f, 0.0f };
        hal_MtxSetRotY(&turn, (f32)((long double)g_Time * 85.0f));
        hal_MtxTransformPoint(&turn, &v, &v);
        g_WheelLightDir = v;
        Wheel_SetAlpha(visibility);

        w->node[0].next = &w->node[1];
        w->node[1].next = g_MenuView.root;
        g_MenuView.root = &w->node[0];
    } else {
        w->letter = 0xFF;
        w->pulse = 0.0f;
    }

    u8 letter = (u8)(s32)(fmod((double)((long double)w->angle + 270.04028f), 360.0) * 0.08055555555555556 + 0.75);
    if (letter >= LETTERS)
        letter -= LETTERS;
    if (letter != w->letter) {
        if (w->letter != 0xFF) {
            Wheel_PlaceLetter(w->letter, 1.0f);
            Menu_SoundToggle();
        }
        w->letter = letter;
        w->pulse = 0.0f;
    }
    const f32 size = pulse ? (f32)((sinl(w->pulse * 6.199999809265137) * 0.2f + 0.1f) * visibility + 1.0f) : 1.0f;
    Wheel_PlaceLetter(letter, size);
    w->pulse = (f32)((long double)g_MenuDelta + w->pulse);
    return letter;
}
RE_HOOK(0x004C3BA0, Wheel_Update);
