// The opening crawl: the logo flies away, the text rises over the planet, then ships cross the screen.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "ai/ai_move.h"
#include "ai/loop_slots.h"
#include "frontend/backdrop.h"
#include "frontend/gallery.h"
#include "frontend/menu.h"
#include "frontend/queue.h"
#include "frontend/save.h"
#include "frontend/scroller.h"
#include "main/hal_helper.h"
#include "main/model.h"
#include "main/speech.h"
#include "musyx/lib.h"
#include "sound/sound.h"
#include "world/l3d.h"
#include "world/spline.h"
#include "main/game_flags.h"

RE_FUNC(0x0040CF70, u8, __fastcall, hal_SetDefaultRenderMode, (u8 mode));
RE_FUNC(0x004069B0, void, __cdecl, hal_BeginFrame, (void));
RE_FUNC(0x00406990, void, __cdecl, hal_Nop_406990, (void));
RE_FUNC(0x00427380, void, __fastcall, hal_MemCopy, (void* dst, const void* src, u32 n));
RE_FUNC(0x0040CEE0, void, __fastcall, hal_ClearObjectViewFlags, (HalObject* object));
RE_FUNC(0x0040CF00, void, __fastcall, hal_UncacheObject, (HalObject* object));

enum {
    CRAFT = 11, SHIPS = 2, LOOPS = 4, GLYPHS = 101,
    TEXT_CRAWL = 0x8A, SEEN_CRAWL = 0x41,
    STATE_LOGO_START = 0, STATE_LOGO = 1, STATE_TEXT = 2, STATE_SINK = 3, STATE_SHIPS = 4
};

// A letter: a mesh of one quad.
typedef struct CrawlRow {
    HalMesh mesh;
    HalQuad quad;                   // +0x10
} CrawlRow;
RE_CHECK_LAYOUT32(sizeof(CrawlRow) == 0x38, "CrawlRow");

// A line of the text.
typedef struct CrawlLine {
    HalObject obj;
    f32* verts;                     // +0x50 also in obj
} CrawlLine;
RE_CHECK_LAYOUT32(sizeof(CrawlLine) == 0x54, "CrawlLine");

// One of the two things of the start: the words "Star Wars" and the logo.
typedef struct CrawlShip {
    const char* name;               // +0x00 a label: see Hangar_ParseLabel
    ModelInst* inst;
    LevelActor* actor;              // where the level puts it
    HalVec3     pos, rot, scale;    // +0x0c
} CrawlShip;
RE_CHECK_LAYOUT32(sizeof(CrawlShip) == 0x30, "CrawlShip");

// A ship of the fly-by at the end.
typedef struct CrawlCraft {
    ModelInst* inst;               // +0x00
    f32         t;                  // +0x04 along its path, 0-1
    f32         volume;             // +0x08 0-1
    SND_EMITTER emitter;            // +0x0c
    SplineSet   path;               // +0x54
    SplinePoint at;                 // +0x60
    HalVec3     origin;             // +0xa8
    u32         unk_b4;
    u8          loop;               // +0xb8 its slot in the engine loops
    u8          unk_b9[3];
} CrawlCraft;
RE_CHECK_LAYOUT32(sizeof(CrawlCraft) == 0xBC, "CrawlCraft");

RE_VAR(0x00556100, CrawlShip [2], g_Ships);
RE_VAR_DEF(0x00556100, 0x60, CrawlShip [2], g_Ships);
RE_VAR(0x00556160, CrawlCraft [11], g_Craft);
RE_VAR_DEF(0x00556160, 0x814, CrawlCraft [11], g_Craft);
RE_VAR(0x00556978, AiLoopSlots [4], g_EngineLoops);
RE_VAR_DEF(0x00556978, 0x270, AiLoopSlots [4], g_EngineLoops);
RE_VAR(0x00556BF0, SND_LISTENER, g_Listener);
RE_VAR_DEF(0x00556BF0, 0x88, SND_LISTENER, g_Listener);
RE_VAR(0x00556C78, u16*, g_GlyphMaterials);
RE_VAR_DEF(0x00556C78, 4, u16*, g_GlyphMaterials);
#define g_SoundRamp         RE_GLOBAL(0x00556C7C, f32)
RE_VAR(0x00556BE8, CrawlRow*, g_Rows);
RE_VAR_DEF(0x00556BE8, 4, CrawlRow*, g_Rows);
#define g_LastListenerPos   RE_GLOBAL(0x005560C0, HalVec3)
#define g_CrawlMatrix       RE_GLOBAL(0x005560D0, HalMatrix)
#define g_LabelName             RE_ARRAY(0x005560A0, char)
RE_VAR(0x005310F8, const char* [11], g_CraftNames);
RE_VAR_DATA(0x005310F8, 0x2c, const char* [11], g_CraftNames,
{
    "dsf", "dsf", "dsf", "dsf", "dsf", "dsf", "dsf", "dsf", "dsf", "dsf", "lnds",
});
RE_VAR(0x00531124, const char* [3], g_PackageNames);
RE_VAR_DATA(0x00531124, 0xc, const char* [3], g_PackageNames,
{
    "feds/dstfghtr", "feds/lander", NULL,
});
#define g_CraftLodDist      RE_ARRAY(0x00531130, f32)
#define g_CraftOffset       RE_GLOBAL(0x00531148, HalVec3)
#define g_GlyphWidths       RE_ARRAY(0x00531154, u8)
#define g_GlyphChars        RE_ARRAY(0x005311BC, u8)
#define g_CrawlReverb       RE_GLOBAL(0x00531228, SAL_REVERB)
#define g_MachineMoveSounds        RE_ARRAY(0x00522774, MoveSound)
#define g_CrawlColour       RE_ARRAY(0x0052BD80, u8)
#define g_ScreenHeight      RE_GLOBAL(0x00542D2E, u16)
#define g_StartLevel        RE_GLOBAL(0x00542D34, u8)
#define g_TextTableLoaded   RE_GLOBAL(0x0054303C, u8)
#define g_LevelResGroup     RE_GLOBAL(0x00543108, s32)
#define g_GameThreadId      RE_GLOBAL(0x00543298, u32)
RE_VAR(0x0054C4B8, LevelFile*, g_Level);

// The object of a craft or ship model: they have one node.
static HalObject* ModelObject(ModelInst* inst)
{
    return inst->nodes[0].draw.objects;
}

static void Link(HalNode* node)
{
    node->next = g_MenuView.root;
    g_MenuView.root = node;
}

HalMatrix* __stdcall Scroller_SetMatrix(f32 y)
{
    const f32 s = hal_Rounded((long double)g_MenuScaleY * 300.0f / (s32)g_ScreenHeight);
    hal_MtxSetScale(&g_CrawlMatrix, s, s, 1.0f);
    hal_MtxAddTranslation(&g_CrawlMatrix, 0.0f, y, 0.0f);
    hal_MtxInverse(&g_MenuView.view, &g_CrawlMatrix);
    return &g_CrawlMatrix;
}
RE_HOOK(0x004C2190, Scroller_SetMatrix);

// Makes the textured quad of a letter and its four vertices.
void __fastcall Scroller_InitRow(HalMesh* row, u16 material, f32 x, f32 y, f32 width, f32 height, f32* verts, u32 first)
{
    row->next = NULL;
    row->unk_04 = 0;
    HalQuad* quad = &((CrawlRow*)row)->quad;
    row->polys = (u32*)quad;
    row->numPolys = 1;
    quad->flags = 0x8E;
    quad->layout = 0x0A0C9005;
    quad->material = (u32)material << 16;
    quad->index[0] = (u16)first;
    quad->index[1] = (u16)(first + 1);
    quad->index[2] = (u16)(first + 3);
    quad->index[3] = (u16)(first + 2);
    static const u16 uv[8] = { 0, 0, 0xFC0, 0, 0xFC0, 0xFC0, 0, 0xFC0 };
    memcpy(quad->uv, uv, sizeof uv);
    memset(quad->rgba, 0xFF, 4);

    for (u32 j = 0; j < 2; j++) {
        const long double vy = ((long double)j - 0.5f) * height + y;
        for (u32 c = 0; c < 2; c++, verts += 3) {
            verts[0] = (f32)(((long double)c - 0.5f) * width + x);
            verts[1] = (f32)vy;
            verts[2] = 0.0f;
        }
    }
}
RE_HOOK(0x004C2800, Scroller_InitRow);

void __fastcall Scroller_UncacheLetters(HalNodeData* data)
{
    for (HalObject* o = data->objects; o != NULL; o = o->next)
        hal_UncacheObject(o);
}
RE_HOOK(0x004C2930, Scroller_UncacheLetters);

void __fastcall Scroller_AddRow(HalObject* object, HalMesh* row)
{
    if (object->prims == NULL) {
        object->prims = row;
        return;
    }
    HalMesh* last = object->prims;
    while (last->next != NULL)
        last = last->next;
    last->next = row;
    row->unk_04 = (u32)(uintptr_t)last;        // the one before; nothing reads it
}
RE_HOOK(0x004C2960, Scroller_AddRow);

void __fastcall Scroller_AddObject(HalNodeData* data, HalObject* object)
{
    HalObject** at = &data->objects;
    while (*at != NULL)
        at = &(*at)->next;
    *at = object;
}
RE_HOOK(0x004C29A0, Scroller_AddObject);

u8 __fastcall Scroller_GetGlyphWidth(u8 c)
{
    for (u32 i = 0; i < GLYPHS; i++)
        if (g_GlyphChars[i] == c)
            return g_GlyphWidths[i];
    return 0;
}
RE_HOOK(0x004C3340, Scroller_GetGlyphWidth);

u16 __fastcall Scroller_GetGlyphMaterial(u8 c)
{
    for (u32 i = 0; i < GLYPHS; i++)
        if (g_GlyphChars[i] == c)
            return g_GlyphMaterials[i];
    return 0xFFFF;
}
RE_HOOK(0x004C3370, Scroller_GetGlyphMaterial);

// Builds the crawl's text, an object per line and a quad per letter, and returns the height it takes. '*' centres a
// line instead of justifying it, '{' and '}' make it the large or the small kind.
f32 __fastcall Scroller_BuildLetters(HalNodeData* data)
{
    const u8* text = (const u8*)Text_Get(TEXT_CRAWL, 0);
    u16 letters = 0;
    for (u16 i = 0; i < strlen((const char*)text); i++)
        if (text[i] != '\n' && text[i] != '*')
            letters++;
    g_Rows = gsys_malloc(letters * sizeof(CrawlRow), 0);
    memset(data, 0, sizeof *data);

    const u8* p = text;
    const u8* wrap = NULL;          // where a line that was too long ends now
    f32 total = 0.0f;
    u32 used = 0;                   // letters before this line
    f32 verts[512][3];
    u8 spaces[256];                 // Quirk: the original has room for 16, then they run into the vertices
    u8 c;
    do {
        CrawlLine* line = gsys_malloc(sizeof(CrawlLine), 0);
        HalObject* obj = &line->obj;
        const u8* lineStart = p;
        const u32 firstLetter = used;
        for (;;) {
            u32 n = 0;              // vertices of the line
            f32 x = 0.0f, scaleX = 1.0f, scaleY = 1.0f;
            u8 numSpaces = 0, centre = 0;
            memset(line, 0, sizeof(CrawlLine));
            obj->flags = 0x160009;
            obj->renderFlags = 1;
            obj->colour = g_CrawlColour[0] | g_CrawlColour[1] << 8 | g_CrawlColour[2] << 16 | (u32)g_CrawlColour[3] << 24;
            CrawlRow* row = &g_Rows[used];
            for (;;) {
                c = *p++;
                if (c == '\n' || c == 0 || p == wrap || (x > 7.7f && c == ' '))
                    break;
                if (c == ' ') {
                    spaces[numSpaces++] = (u8)n;
                    x = hal_Rounded((long double)x + 0.28f);
                } else if (c == '*') {
                    centre = 1;
                } else if (c == '{') {
                    scaleX = 1.2f;
                    scaleY = 1.8f;
                    x = 0.100000024f;
                } else if (c == '}') {
                    scaleX = 0.869565248f;
                    scaleY = 0.76923078f;
                    x = -0.0652173758f;
                } else {
                    Scroller_InitRow(&row->mesh, Scroller_GetGlyphMaterial(c), x, total, scaleX, scaleY, verts[n], n);
                    Scroller_AddRow(obj, &row->mesh);
                    n += 4;
                    const u8 w = Scroller_GetGlyphWidth(c);
                    used++;
                    row++;
                    x = hal_Rounded((long double)w * scaleX * 0.015625f + x);
                }
            }

            wrap = NULL;
            if (n != 0) {
                f32* v = gsys_malloc(n * 12, 0);
                obj->verts = v;
                line->verts = v;
                hal_MemCopy(v, verts, n * 12);
                obj->numVerts = (u16)n;
            }
            hal_ClearObjectViewFlags(obj);
            if (n == 0)
                break;

            f32* v = line->verts;
            const long double end = (long double)Scroller_GetGlyphWidth(0) * scaleX * 0.015625f + v[3 * (n - 4)];
            if (!centre) {
                long double extra = 8.7f - end;
                extra = numSpaces != 0 ? extra / numSpaces : extra * 0.5f;
                if (extra < -0.1f) {
                    // too long: back to the space before the last word, and set the line again
                    gsys_free(v);
                    const u8* s = p - 2;
                    if (*s != ' ')
                        do
                            s--;
                        while (*s != ' ');
                    p = lineStart;
                    wrap = s + 1;
                    used = firstLetter;
                    continue;
                }
                if (c != '\n' && c != 0)
                    for (u32 s = 0; s < numSpaces; s++)
                        for (u32 k = spaces[s]; k < n; k++)
                            v[3 * k] = hal_Rounded(extra + v[3 * k]);
            } else {
                const f32 shift = hal_Rounded((8.7f - end) * 0.5f);
                for (u32 k = 0; k < n; k++)
                    v[3 * k] = hal_Rounded((long double)shift + v[3 * k]);
            }
            for (u32 k = 0; k < n; k++)
                v[3 * k] = hal_Rounded((long double)v[3 * k] - 4.35f);
            break;
        }
        Scroller_AddObject(data, obj);
        total = hal_Rounded((long double)total + 1.2f);
    } while (c != 0);

    hal_MtxIdentity(&data->local);
    return total;
}
RE_HOOK(0x004C2220, Scroller_BuildLetters);

// Puts the listener where the crawl's camera is, facing as it does.
static void Listener(const HalMatrix* m, HalVec3* pos, HalVec3* heading, HalVec3* up)
{
    *pos = m->t;
    *heading = (HalVec3){ m->m[2], m->m[5], m->m[8] };
    *up = (HalVec3){ -m->m[1], -m->m[4], -m->m[7] };
}

void __cdecl Scroller_UpdateSound(void)
{
    Sound_Init();
    sndSetReverb(0, &g_CrawlReverb);
    Sound_LoadSongGroup(0);
    Audio_LoadSong(0);
    Sound_SongPlay(0, NULL);
    sndVolume(0x7F, 0, 0xFD);
    sndVolume(0x6E, 500, 0xFE);
    for (u32 i = 0; i < LOOPS; i++)
        AiLoopSlots_Reset(&g_EngineLoops[i]);

    for (u32 i = 0; i < CRAFT; i++) {
        CrawlCraft* craft = &g_Craft[i];
        Spline_Eval(&craft->path, &craft->at, 0.0f);
        const HalVec3 pos = {
            (f32)((long double)g_CraftOffset.x + craft->origin.x + craft->at.pos.x),
            (f32)((long double)craft->at.pos.y + craft->origin.y + g_CraftOffset.y),
            (f32)((long double)craft->at.pos.z + craft->origin.z + g_CraftOffset.z),
        };
        const HalVec3 still = { 0.0f, 0.0f, 0.0f };
        craft->loop = 0xFF;
        if (g_CraftNames[i][0] == 'd')
            Sfx_AddEmitter(&craft->emitter, &pos, &still, 0x2A);
        else if (g_CraftNames[i][0] == 'l')
            Sfx_AddEmitter(&craft->emitter, &pos, &still, 0x2B);
    }

    HalVec3 pos, heading, up;
    Listener(Scroller_SetMatrix(0.0f), &pos, &heading, &up);
    long double n = 1.0f / sqrtl((long double)heading.z * heading.z + (long double)heading.y * heading.y
                                 + (long double)heading.x * heading.x);
    heading.x = (f32)(n * heading.x);
    heading.y = (f32)(n * heading.y);
    heading.z = (f32)(n * heading.z);
    // the length of up is taken from its third part before that is stored
    const long double z = up.z;
    n = 1.0f / sqrtl(z * z + (long double)up.y * up.y + (long double)up.x * up.x);
    up.x = (f32)(n * up.x);
    up.y = (f32)(n * up.y);
    up.z = (f32)(z * n);
    // Quirk: the heading is also passed as the listener's speed.
    sndAddListener(&g_Listener, (const SND_FVECTOR*)&pos, (const SND_FVECTOR*)&heading, (const SND_FVECTOR*)&heading,
                   (const SND_FVECTOR*)&up, 170.0f, 170.0f, 1400.0f, 0, 0x7F);
}
RE_HOOK(0x004C29D0, Scroller_UpdateSound);

// Moves the listener with the camera and the emitters with their craft.
void __stdcall Scroller_MoveSound(f32 y)
{
    if (y == 0.0f) {
        g_SoundRamp = 0.0f;
    } else {
        const long double ramp = (long double)g_MenuDelta * 0.2f + g_SoundRamp;
        g_SoundRamp = (f32)ramp;
        if (!(ramp < 1.0f))
            g_SoundRamp = 1.0f;
    }

    HalVec3 pos, heading, up, speed = { 0.0f, 0.0f, 0.0f };
    Listener(Scroller_SetMatrix(y), &pos, &heading, &up);
    if (g_MenuDelta > 0.0f) {
        speed.x = (f32)(((long double)pos.x - g_LastListenerPos.x) / g_MenuDelta);
        speed.y = (f32)(((long double)pos.y - g_LastListenerPos.y) / g_MenuDelta);
        speed.z = (f32)(((long double)pos.z - g_LastListenerPos.z) / g_MenuDelta);
    }
    g_LastListenerPos = pos;
    sndUpdateListener(&g_Listener, (const SND_FVECTOR*)&pos, (const SND_FVECTOR*)&speed, (const SND_FVECTOR*)&heading,
                      (const SND_FVECTOR*)&up, 0x7F);

    for (u32 i = 0; i < CRAFT; i++) {
        CrawlCraft* craft = &g_Craft[i];
        const HalVec3 at = {
            (f32)((long double)craft->at.pos.x + craft->origin.x + g_CraftOffset.x),
            (f32)((long double)g_CraftOffset.y + craft->at.pos.y + craft->origin.y),
            (f32)((long double)craft->at.pos.z + craft->origin.z + g_CraftOffset.z),
        };
        // the path's length, a twelfth of it covered a second
        const long double v = (long double)((const f32*)craft->path.knots)[craft->path.numPoints - 3] * 0.083333336f;
        const HalVec3 vel = { (f32)(v * craft->at.dir.x), (f32)(v * craft->at.dir.y), (f32)(v * craft->at.dir.z) };

        if (craft->t > 0.0f && craft->volume < 1.0f) {
            const long double volume = (long double)g_MenuDelta + craft->volume;
            craft->volume = hal_Rounded(volume);
            if (!(volume < 1.0f)) {
                craft->volume = 1.0f;
                if (i != CRAFT - 1)
                    craft->loop = AiLoopSlots_Start(&g_EngineLoops[i % LOOPS], &at, 0x1C);
            }
        }

        const u32 sound = i == CRAFT - 1 ? 0x2B : 0x2A;
        const u8 level = (u8)(s32)((long double)g_MachineMoveSounds[sound].maxVol * craft->volume);
        sndUpdateEmitter(&craft->emitter, (const SND_FVECTOR*)&at, (const SND_FVECTOR*)&vel, level, NULL);
        AiLoopSlots_Move(&g_EngineLoops[i % LOOPS], craft->loop, &at);
    }
}
RE_HOOK(0x004C2C70, Scroller_MoveSound);

// A label's model name: what follows its first character, up to '#' or '*'.
char* __fastcall Hangar_ParseLabel(const char* name)
{
    u32 n = 0;
    for (const char* s = name + 1; *s != 0 && *s != '#' && *s != '*'; s++)
        g_LabelName[n++] = *s;
    g_LabelName[n] = 0;
    return g_LabelName;
}
RE_HOOK(0x004C32F0, Hangar_ParseLabel);

static void Place(HalMatrix* m, HalVec3 scale, HalVec3 rot, f32 x, f32 y, f32 z)
{
    hal_MtxSetScale(m, scale.x, scale.y, scale.z);
    hal_MtxRotateX(m, rot.x);
    hal_MtxRotateY(m, rot.y);
    hal_MtxRotateZ(m, rot.z);
    hal_MtxAddTranslation(m, x, y, z);
}

// Makes the models of the start and of the fly-by.
void __cdecl Scroller_StartFlyBy(void)
{
    g_Ships[0].name = (const char*)RE_ADDR(0x005312B0);      // "+starwars"
    g_Ships[1].name = (const char*)RE_ADDR(0x0053129C);      // "-starwars_logo"
    for (u32 i = 0; i < SHIPS; i++) {
        CrawlShip* ship = &g_Ships[i];
        ship->inst = Model_CreateInst(Hangar_ParseLabel(ship->name), NULL);
        const LevelActor* actor = L3d_FindByName(ship->name + 1);
        ship->actor = (LevelActor*)actor;
        memcpy(&ship->pos, &actor->pos, sizeof ship->pos);
        memcpy(&ship->rot, &actor->euler, sizeof ship->rot);
        const HalVec3* scale = &actor->scale;
        const f32 size = *(const f32*)&ship->inst->def->scale;
        ship->scale.x = (f32)((long double)size * scale->x);
        ship->scale.y = (f32)((long double)size * scale->y);
        ship->scale.z = (f32)((long double)size * scale->z);
        Place(&ship->inst->nodes[0].draw.local, ship->scale, ship->rot, ship->pos.x, ship->pos.y, ship->pos.z);
    }

    ModelObject(g_Ships[0].inst)->renderFlags |= 1;
    ModelObject(g_Ships[1].inst)->renderFlags |= 1;
    memset(&ModelObject(g_Ships[0].inst)->colour, 0xFF, 4);
    memcpy(&ModelObject(g_Ships[1].inst)->colour, g_CrawlColour, 4);

    for (u16 i = 0; i < CRAFT && g_PackageNames[i] != NULL; i++)
        Model_LoadPackage(g_PackageNames[i], NULL, 1, 0x10000, 0, 0, 0);

    for (u32 i = 0; i < CRAFT; i++) {
        CrawlCraft* craft = &g_Craft[i];
        craft->t = (f32)((long double)(s32)i * -0.03f);
        craft->volume = 0.0f;
        craft->inst = Model_CreateInst(g_CraftNames[i], NULL);
        craft->inst->lodDist = g_CraftLodDist;
        HalObject* obj = ModelObject(craft->inst);
        obj->renderFlags |= 1;
        memset(&obj->colour, 0xFF, 4);
        const AiPathDef* path = (const AiPathDef*)g_Level->paths[i];
        const f32* knots = Path_Lengths(path);
        craft->path.numPoints = path->numPoints;
        craft->path.knots = knots;
        craft->path.offset = ((const u32*)knots)[path->numPoints - 2];
        craft->origin = path->pos;
        craft->at.bank = 2.0f;
        craft->at.segment = 0;
        craft->at.cacheHandle = 0xFFFFFFFF;
    }
    g_Craft[CRAFT - 1].at.bank = 0.0f;
}
RE_HOOK(0x004C2FE0, Scroller_StartFlyBy);

// The view, the fog and the crawl's own font, one material a character.
void __cdecl Scroller_InitView(void)
{
    g_MenuView.zNear = 0.1171875f;
    g_MenuView.zFar = 78.125f;
    hal_SetDefaultRenderMode(0);
    hal_SetFogColor(0, 0, 0);
    hal_EnableFog(1);
    g_StartLevel = LEVEL_MENU;
    L3d_Load("frontend/starwars");

    char name[32];
    sprintf(name, "fonts/starwars50");
    const u32 length = gsys_GetResourceLength(g_LevelResGroup, name);
    g_GlyphMaterials = gsys_malloc(GLYPHS * sizeof(u16), 0);
    u8* file = gsys_malloc(length, 0);
    const u32 size = gsys_GetResourceSize(g_LevelResGroup, name);
    const s32 slot = gsys_LoadResource(g_GameThreadId, NULL, g_LevelResGroup, name, 0);
    gsys_GetData(g_GameThreadId, NULL, slot, 0, size, file);
    gsys_UnloadResource(g_GameThreadId, slot);

    HalMaterial material;
    HalTexInfo texture;
    memset(&material, 0, sizeof material);
    memset(&texture, 0, sizeof texture);
    material.flags = 1;
    texture.flags = 0x20000104;
    texture.name = material.name;
    texture.width = 0x40;
    texture.height = 0x40;
    texture.mipCount = 1;
    for (u32 i = 0; i < GLYPHS; i++) {
        material.name[0] = (char)g_GlyphChars[i];
        texture.mip[0] = file + 0x10 + i * 0x800;
        g_GlyphMaterials[i] = hal_MaterialCreateAuto(&material, &texture, 0);
    }
    gsys_free(file);
}
RE_HOOK(0x004C33A0, Scroller_InitView);

// The colour of the letters and of the logo while the screen fades to black.
static void Fade(u8* colour, f32 fade)
{
    for (u32 k = 0; k < 3; k++)
        colour[k] = (u8)(s32)((long double)(s32)g_CrawlColour[k] * fade);
}

// A craft of the fly-by at its place on its path, turned along it.
static void Fly(CrawlCraft* craft, u8* done)
{
    ModelInst* inst = craft->inst;
    HalMatrix* m = &inst->nodes[0].draw.local;
    const f32 size = hal_Rounded((long double)*(const f32*)&inst->def->scale * 0.001f);
    const f32 t = hal_Rounded((long double)g_MenuDelta * 0.083333336f + craft->t);
    craft->t = t;
    if (t > 0.8f)
        *done = 1;
    const f32 u = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    Spline_Eval(&craft->path, &craft->at,
                (f32)((long double)((const f32*)craft->path.knots)[craft->path.numPoints - 3] * u));

    const HalVec3 fwd = craft->at.fwd, up = craft->at.up;
    const long double cx = (long double)fwd.y * up.z - (long double)up.y * fwd.z;
    const f32 cy = (f32)((long double)fwd.z * up.x - (long double)up.z * fwd.x);
    const f32 cz = (f32)((long double)up.y * fwd.x - (long double)fwd.y * up.x);
    memset(m, 0, sizeof *m);
    m->m[0] = up.x;
    m->m[1] = (f32)cx;
    m->m[2] = fwd.x;
    m->m[3] = up.y;
    m->m[4] = cy;
    m->m[5] = fwd.y;
    m->m[6] = up.z;
    m->m[7] = cz;
    m->m[8] = fwd.z;
    hal_MtxPreScale(m, size, size, size);
    hal_MtxAddTranslation(m, (f32)((long double)craft->origin.x + craft->at.pos.x + g_CraftOffset.x),
                          (f32)((long double)craft->at.pos.y + craft->origin.y + g_CraftOffset.y),
                          (f32)((long double)craft->at.pos.z + craft->origin.z));
    Link(&inst->nodes[0].node);
}

void __cdecl Scroller_Run(void)
{
    if (!g_TextTableLoaded)
        Gallery_Run(GALLERY_TIME);
    Menu_Open(4, -1, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
    Scroller_InitView();

    Backdrop* planet = Backdrop_Load((const char*)RE_ADDR(0x00531294), 2, 0x40, 0x20, 0, 0);     // "planet"
    planet->bitmap->x = (f32)((long double)g_MenuScaleX * 640.0f * -0.5f);
    planet->bitmap->y = (f32)((long double)g_MenuScaleY * 300.0f * 0.5f);
    planet->bitmap->scaleX = hal_Rounded((long double)planet->bitmap->scaleX * g_MenuScaleX);
    planet->bitmap->scaleY = hal_Rounded((long double)planet->bitmap->scaleY * g_MenuScaleY);
    BitmapList_Add(g_MenuBitmaps, planet->bitmap, 0xA);
    Scroller_StartFlyBy();

    HalNodeData text;
    HalNode textNode;
    memset(&textNode, 0, sizeof textNode);
    textNode.data = &text;
    const f32 length = Scroller_BuildLetters(&text);
    const u8 seen = Save_IsSeen(SEEN_CRAWL);
    const f32 speed = (f32)((long double)length * 0.034722224f * 1.05f);

    u8 done = 0, shipShown = 1, started = 0;
    f32 fade = 1.0f, sink = 0.0f, y = -5.0f, fogEnd = 1.1f, fogStart = 15.0f, shipZ = 10.6f, offset = 0.0f,
        endTimer = 0.1f, time = 0.0f, shipsTime = 0.0f;
    u32 state = STATE_LOGO_START, frames = 0;
    Scroller_UpdateSound();

    for (;;) {
        g_MenuDelta = Frontend_GetFrameDelta();
        gsys_PollInput();
        Input_Poll();
        time = hal_Rounded((long double)g_MenuDelta + time);
        hal_Nop_406990();
        hal_BeginFrame();
        g_MenuView.root = NULL;
        g_MenuView.overlays = BitmapList_Link(g_MenuBitmaps, -1);
        Scroller_SetMatrix(offset);
        Scroller_MoveSound(offset);
        // the words "Star Wars" are drawn first, without the depth of the rest
        Link(&g_Ships[0].inst->nodes[0].node);
        hal_SetBorderFlagA(1);
        hal_RenderView(&g_MenuView);
        hal_FinishView();
        g_MenuView.root = NULL;
        g_MenuView.overlays = NULL;

        f32 textX = 0.2f;
        u8 showText = 0;
        switch (state) {
        case STATE_LOGO_START:
            hal_MtxSetTranslation(&text.local, 0.6f, y, 4.2f);
            hal_MtxRotateX(&text.local, -72.0f);
            hal_MtxAddTranslation(&text.local, 0.0f, -0.12f, 0.0f);
            Link(&textNode);
            state = STATE_LOGO;
            // fall through
        case STATE_LOGO: {
            const long double z = (long double)g_MenuDelta * 10.0f + shipZ;
            shipZ = (f32)z;
            if (z > 140.0f) {
                fogStart = 15.0f;
                fogEnd = 1.5f;
                shipShown = 0;
                state = STATE_TEXT;
            }
            if (shipZ > 90.0f) {
                y = hal_Rounded(y - (long double)g_MenuDelta * speed * 0.6060606f);
                showText = 1;
            }
            break;
        }
        case STATE_TEXT:
            y = hal_Rounded(y - (long double)g_MenuDelta * speed * 0.6060606f);
            showText = 1;
            if (time > 82.5f) {
                const long double end = (long double)g_MenuDelta * 0.5f + fogEnd;
                fogEnd = (f32)end;
                if (!(end < 2.5f)) {
                    state = STATE_SINK;
                    showText = 0;
                }
            }
            break;
        case STATE_SINK: {
            const long double s = (long double)g_MenuDelta * 0.25f + sink;
            sink = (f32)s;
            if (s > 1.0f)
                sink = 1.0f;
            const long double v = (long double)Math_EaseInOut(sink) * 5.0f;
            offset = (f32)v;
            const long double drop = v > 2.1f ? ((long double)offset - 2.1f) * 44.137928f : 0.0f;
            planet->bitmap->y = (f32)((long double)g_MenuScaleY * 300.0f * 0.5f - drop * g_MenuScaleY);
            if (sink == 1.0f) {
                fogEnd = 1.5f;
                fogStart = 20.0f;
                Scroller_UncacheLetters(&text);
                state = STATE_SHIPS;
            }
            break;
        }
        case STATE_SHIPS: {
            const long double s = (long double)g_MenuDelta + shipsTime;
            shipsTime = (f32)s;
            if (s > 0.3f && !started)
                started = 1;
            for (u32 i = 0; i < CRAFT; i++)
                Fly(&g_Craft[i], &done);
            break;
        }
        }
        if (showText) {
            hal_MtxSetTranslation(&text.local, textX, y, 4.2f);
            hal_MtxRotateX(&text.local, -72.0f);
            hal_MtxAddTranslation(&text.local, 0.0f, -0.12f, 0.0f);
            Link(&textNode);
        }

        if (shipShown) {
            CrawlShip* logo = &g_Ships[1];
            logo->pos.z = shipZ;
            const HalVec3 scale = { (f32)((long double)logo->scale.x * 0.2f), (f32)((long double)logo->scale.y * 0.2f),
                                    (f32)((long double)logo->scale.z * 0.2f) };
            Place(&logo->inst->nodes[0].draw.local, scale, logo->rot, logo->pos.x, logo->pos.y,
                  (f32)((long double)logo->pos.z * 0.2f));
            Link(&logo->inst->nodes[0].node);
        } else if (++frames == 4) {
            Model_FreeInst(g_Ships[1].inst);
            g_Ships[1].inst = NULL;
        } else if (frames == 8) {
            BitmapList_SetVisible(g_MenuBitmaps, planet->bitmap, 1);
        }

        hal_SetFog(0, 0, 0, fogStart, fogEnd);
        hal_SetBorderFlagA(0);
        hal_RenderView(&g_MenuView);
        hal_TerminateFrameDL();
        hal_EndFrame();

        if (seen && (Input_Buttons(0) & 0x9000))
            done = 1;
        if (!done)
            continue;

        if (fade == 1.0f) {
            sndVolume(0, 1500, 0xFD);
            sndVolume(0, 1500, 0xFE);
        }
        const long double f = (long double)fade - g_MenuDelta;
        fade = (f32)f;
        if (f < 0.0f) {
            const long double t = (long double)endTimer - g_MenuDelta;
            fade = 0.0f;
            endTimer = (f32)t;
            if (t < 0.0f)
                break;
        }
        const u8 level = (u8)(s32)((long double)fade * 255.0f);
        planet->bitmap->flags |= 2;
        planet->bitmap->rgba[0][0] = planet->bitmap->rgba[0][1] = planet->bitmap->rgba[0][2] = level;
        planet->bitmap->rgba[0][3] = 0xFF;
        if (g_Ships[0].inst != NULL) {
            u8* colour = (u8*)&ModelObject(g_Ships[0].inst)->colour;
            colour[0] = colour[1] = colour[2] = level;
            colour[3] = 0xFF;
        }
        if (g_Ships[1].inst != NULL)
            Fade((u8*)&ModelObject(g_Ships[1].inst)->colour, fade);
        for (HalObject* o = text.objects; o != NULL; o = o->next)
            Fade((u8*)&o->colour, fade);
        for (u32 i = 0; i < CRAFT; i++) {
            u8* colour = (u8*)&ModelObject(g_Craft[i].inst)->colour;
            colour[0] = colour[1] = colour[2] = level;
            colour[3] = 0xFF;
        }
    }

    sndSilence();
    while (!sndIsIdle()) {
    }
    Save_SetSeen(SEEN_CRAWL);
    Menu_Close();
}
RE_HOOK(0x004C15D0, Scroller_Run);
