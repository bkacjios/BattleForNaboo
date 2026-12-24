// The secondary weapon's sights: the aiming marks ahead of the craft, the lock markers on a target and the point where
// a lobbed shot lands.
#include <math.h>
#include "re/hook.h"
#include "main/object.h"
#include "craft/players.h"
#include "craft/secondary.h"
#include "dx_glue/screen_size.h"

#ifdef RE_ENHANCEMENTS
#define LAYOUT_WIDTH(view) screen_LayoutWidth()
#define INV_ASPECT (1.0f / RE_GLOBAL(0x005F54C8, f32))      // g_halAspect
#else
#define LAYOUT_WIDTH(view) (view)->width
#define INV_ASPECT 0.75f
#endif

#define g_LoopFlags       RE_GLOBAL(0x00543854, u32)
#define g_MarkerCorners   RE_ARRAY(0x00532BB8, u8)            // [5][2] centre of each lock marker picture
#define g_MarkerOffsets   RE_ARRAY(0x00532BC8, f32)           // [5][2] its place around the target

static void Link(HalView* view, HalBitmap* e)
{
    HalBitmap* bm = e;
    bm->next = view->overlays;
    view->overlays = bm;
}

// The cotangent of half the field of view.
static f32 Focal(const HalView* view)
{
    long double a = (long double)view->fovDeg * 0.008726646f;
    return hal_Rounded(cosl(a) / sinl(a));
}

// A point in the view: x and y in half screens, z its depth.
static void Project(const HalView* view, f32 focal, HalVec3* p)
{
    HalVec3 v;
    hal_MtxTransformPoint(&view->view, p, &v);
    p->x = hal_Rounded((long double)focal * v.x / v.z * INV_ASPECT);
    p->y = hal_Rounded((long double)focal * v.y / v.z);
    p->z = v.z;
}

// Puts a mark of 2 * half pixels (at 640x480) on a projected point.
static void Place(const HalView* view, HalBitmap* e, f32 x, f32 y, f32 sx, f32 sy, f32 half)
{
    HalBitmap* bm = e;
    bm->x = (f32)((long double)(view->width / 2) * x - (long double)sx * half);
    bm->y = (f32)((long double)(view->height / 2) * y - (long double)sy * half);
    bm->scaleX = (f32)((long double)LAYOUT_WIDTH(view) * 0.003125f);
    bm->scaleY = (f32)((long double)view->height * 0.004166667f);
}

static void MarkColour(Secondary* s, HalBitmap* e)
{
    u8 lockedFading = (s->type == SECONDARY_BOMB || s->type == SECONDARY_LOBBED_BOMB) && s->state != SECST_IDLE;
    Secondary_LockColor(e->rgba[0], s->level, s->showSights, s->state != SECST_IDLE, lockedFading, s->alphaScale);
}

// The two points the sights are drawn on: 16 ahead of the craft and `scale` * 48 ahead.
static void SightPoints(const ObjBody* body, f32 scale, HalVec3* near, HalVec3* far)
{
    const HalVec3* pos = &body->frame.pos;
    const HalVec3* fwd = &body->frame.fwd;
    near->x = hal_Rounded((long double)fwd->x * 16.0f + pos->x);
    near->y = hal_Rounded((long double)fwd->y * 16.0f + pos->y);
    near->z = hal_Rounded((long double)fwd->z * 16.0f + pos->z);
    far->x = hal_Rounded((long double)scale * fwd->x * 48.0f + pos->x);
    far->y = hal_Rounded((long double)scale * fwd->y * 48.0f + pos->y);
    far->z = hal_Rounded((long double)scale * fwd->z * 48.0f + pos->z);
}

// Not in secondary.h: gameloop.c calls it by address.
void __fastcall Craft_DrawHud(u32 unit, HalView** viewRef, const ObjBody* body)
{
    u32 options = g_GameConfig->statusFlags;
    if ((options & CRAFTST_IN_HANGAR) == CRAFTST_IN_HANGAR ||
        (options & CRAFTST_LEAVES_HANGAR) == CRAFTST_LEAVES_HANGAR || (g_LoopFlags & 0x200))
        return;
    Secondary* s = &g_Secondaries[unit & 0xFF];
    s32 level = g_GameConfig->craftType;
    f32 scale = 2.0f;
    f32 sx = hal_Rounded((long double)LAYOUT_WIDTH(*viewRef) * 0.0015625f);
    f32 sy = hal_Rounded((long double)(*viewRef)->height * 0.0020833334f);
    if (level == 7)
        scale = 3.2f;
    else if (level == 11 || level == 6 || level == 4)
        scale = 3.0f;

    HalVec3 p[2];
    if (s->showSights) {
        SightPoints(body, scale, &p[0], &p[1]);
        f32 focal = Focal(*viewRef);
        for (int i = 0; i < 2; i++)
            Project(*viewRef, focal, &p[i]);
        if ((g_GameConfig->statusFlags & CRAFTST_GROUND) != CRAFTST_GROUND) {
            Place(*viewRef, &s->hud[0], p[0].x, p[0].y, sx, sy, 32.0f);
            MarkColour(s, &s->hud[0]);
            Link(*viewRef, &s->hud[0]);
        }
        Place(*viewRef, &s->hud[1], p[1].x, p[1].y, sx, sy, 16.0f);
        MarkColour(s, &s->hud[1]);
        Link(*viewRef, &s->hud[1]);
    }

    switch (s->type) {
    case SECONDARY_HOMING_MISSILE:
    case SECONDARY_HOMING_TORPEDO:
    case SECONDARY_LOBBED_BOMB: {
        if (s->state == SECST_IDLE)
            return;
        SightPoints(body, scale, &p[0], &p[1]);
        f32 focal = Focal(*viewRef);
        for (int i = 0; i < 2; i++)
            Project(*viewRef, focal, &p[i]);
        Place(*viewRef, &s->hud[8], p[0].x, p[0].y, sx, sy, 32.0f);
        s->hud[8].rgba[0][3] = (u8)(s32)((long double)s->level * s->alphaScale);
        Link(*viewRef, &s->hud[8]);
        Place(*viewRef, &s->hud[9], p[1].x, p[1].y, sx, sy, 16.0f);
        s->hud[9].rgba[0][3] = s->hud[8].rgba[0][3];
        Link(*viewRef, &s->hud[9]);
        if (!s->locked || Obj_Get(s->target) == NULL)
            return;
        HalVec3 aim = s->aim, t;
        focal = Focal(*viewRef);
        hal_MtxTransformPoint(&(*viewRef)->view, &aim, &t);
        if (!(t.z < 0.1f)) {
            HalVec3 mark;
            mark.z = t.z;
            mark.x = hal_Rounded((long double)focal * t.x / t.z * INV_ASPECT);
            mark.y = hal_Rounded((long double)focal * t.y / t.z);
            if (!(fabsl(mark.x) > (double)1.1f) && !(fabsl(mark.y) > (double)1.1f)) {
                long double size = (long double)focal * 3.0f / t.z;
                if (size < 1.0f)
                    size = 1.0f;
                else if (size > 5.0f)
                    size = 5.0f;
                f32 sizeY = hal_Rounded((*viewRef)->height * size * 0.0020833334f);
                long double sizeX = size * LAYOUT_WIDTH(*viewRef) * 0.0015625f;
                for (int i = 0; i < 5; i++) {
                    const u8* corner = &g_MarkerCorners[i * 2];
                    const f32* off = &g_MarkerOffsets[i * 2];
                    HalBitmap* bm = &s->hud[3 + i];
                    bm->x = (f32)((long double)((*viewRef)->width / 2) * mark.x + sizeX * off[0] -
                                  (long double)corner[0] * sx);
                    bm->y = (f32)((long double)((*viewRef)->height / 2) * mark.y + (long double)sizeY * off[1] -
                                  (long double)corner[1] * sy);
                    bm->scaleX = (f32)((long double)LAYOUT_WIDTH(*viewRef) * 0.003125f);
                    bm->scaleY = (f32)((long double)(*viewRef)->height * 0.004166667f);
                    Link(*viewRef, &s->hud[3 + i]);
                }
                return;
            }
        }
        s->locked = 0;
        s->target = 0xFFFF;
        break;
    }
    case SECONDARY_BOMB: {
        if (s->state == SECST_IDLE || !s->aimFound)
            return;
        HalVec3 mark;
        f32 focal = Focal(*viewRef);
        hal_MtxTransformPoint(&(*viewRef)->view, &s->aim, &mark);
        if (!(mark.z > (*viewRef)->zNear) || !(mark.z < (*viewRef)->zFar))
            return;
        mark.x = hal_Rounded((long double)focal * mark.x / mark.z * INV_ASPECT);
        mark.y = hal_Rounded((long double)focal * mark.y / mark.z);
        if (!(fabsl(mark.x) < (double)1.1f) || !(fabsl(mark.y) < (double)1.1f))
            return;
        Place(*viewRef, &s->hud[2], mark.x, mark.y, sx, sy, 20.0f);
        s->hud[2].rgba[0][3] = s->level;
        Link(*viewRef, &s->hud[2]);
        break;
    }
    }
}
RE_HOOK(0x004E2C70, Craft_DrawHud);
