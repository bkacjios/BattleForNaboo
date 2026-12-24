// Debug text overlay (font loader, queue and display list emitter) and screen capture.
#include <string.h>
#include "re/hook.h"
#include "gsys/gsys.h"
#include "hal/hal.h"
#include "hal/hal_dl.h"

#define g_halDebugChars        RE_ARRAY(0x00590F60, HalDebugChar)   // [0x800]
#define g_halDebugCharCount    RE_GLOBAL(0x00594904, s16)
#define g_halDebugFontMaterial RE_GLOBAL(0x00594906, u16)
#define g_halDebugEnable       RE_GLOBAL(0x00594908, u8)
#define g_halDebugCursorX      RE_GLOBAL(0x0059490A, u16)
#define g_halDebugCursorY      RE_GLOBAL(0x0059490C, u16)
#define g_halDebugFontW        RE_GLOBAL(0x0059490E, u16)           // font texture size
#define g_halDebugFontH        RE_GLOBAL(0x00594910, u16)
#define g_halDebugCharset      ((const char*)RE_IMAGE_PTR(*RE_IMAGE(0x0051FA90, u32)))   // 21 characters per row of the font image
#define g_halRenderModeFog     RE_GLOBAL(0x006024D0, f32)
#define g_halWidth             RE_GLOBAL(0x005F54C0, s16)
#define g_halModeHeight        RE_GLOBAL(0x005F54C6, s16)
#define g_AppActive            RE_GLOBAL(0x005FB870, u8)

// Load the "dbg_font" image from the "dbg_data" resource group, create its material and turn the overlay on with the
// cursor at (16, 16). The image is: +0 kind, +8 width, +0xa height, +0x10 palette, +0x40 texels. Leaves the overlay
// off if the resource group is missing. The original leaves the unused fields of both descriptions uninitialised; they
// are only copied (material) or not read (texture), and garbage flags stay nonzero with the textured bit set.
void __fastcall hal_DebugFontInit(u32 thread)
{
    g_halDebugEnable = 0;
    g_halDebugCharCount = 0;
    s32 group = gsys_RegisterResource("dbg_data");
    if (group == -1)
        return;
    u32 len = gsys_GetResourceLength(group, "dbg_font");
    u8* img = gsys_malloc(len, 8);
    s32 slot = gsys_LoadResource(thread, NULL, group, "dbg_font", 0);
    gsys_GetData(thread, NULL, slot, 0, len, img);
    gsys_UnloadResource(thread, slot);

    HalMaterial mat;
    HalTexInfo tex;
    memset(&mat, 0, sizeof mat);
    memset(&tex, 0, sizeof tex);
    memcpy(mat.name, "dbg_fontmat", 12);
    tex.mip[0] = img + 0x40;
    tex.palette = img + 0x10;
    tex.name = "dbg_fonttex";
    tex.width = *(u16*)(img + 8);
    tex.height = *(u16*)(img + 0xa);
    g_halDebugFontW = tex.width;
    g_halDebugFontH = tex.height;
    tex.mipCount = 1;
    tex.flags = *(u32*)img | HALTEXF_COLOURKEY;
    g_halDebugFontMaterial = hal_MaterialCreateAuto(&mat, &tex, 1);
    gsys_free(img);
    gsys_UnregisterResource(group);
    g_halDebugEnable = 1;
    g_halDebugCursorX = 0x10;
    g_halDebugCursorY = 0x10;
}
RE_HOOK(0x00422B20, hal_DebugFontInit);

// Queue one character at a pixel position; dropped when the overlay is off or the 0x800 character queue is full.
void __fastcall hal_DebugPutChar(s16 x, s16 y, char c)
{
    s16 n = g_halDebugCharCount;
    if (n >= 0x800 || !g_halDebugEnable)
        return;
    g_halDebugChars[n].x = x;
    g_halDebugChars[n].y = y;
    g_halDebugChars[n].c = c;
    g_halDebugCharCount = n + 1;
}
RE_HOOK(0x004229C0, hal_DebugPutChar);

// Put the debug cursor at a cell of the 8x8 grid that starts at (16, 16).
void __fastcall hal_DebugSetCursor(s32 column, s32 row)
{
    g_halDebugCursorX = (u16)(column * 8 + 0x10);
    g_halDebugCursorY = (u16)(row * 8 + 0x10);
}
RE_HOOK(0x00422A30, hal_DebugSetCursor);

// Print a string at the debug cursor (8x8 cells; \t = next multiple of 64, \n = new line at x = 16, space advances
// without drawing). Leaves the cursor at the start of the next line.
void __fastcall hal_DebugPrint(const char* s)
{
    if (!*s) {
        g_halDebugCursorY += 8;
        g_halDebugCursorX = 0x10;
        return;
    }
    u16 x = g_halDebugCursorX;
    for (; *s; s++) {
        switch (*s) {
        case '\t':
            x = (u16)((x & 0xffc0) + 0x40);
            break;
        case '\n':
            g_halDebugCursorY += 8;
            x = 0x10;
            break;
        case ' ':
            x += 8;
            break;
        default:
            hal_DebugPutChar((s16)x, (s16)g_halDebugCursorY, *s);
            x = (u16)(g_halDebugCursorX + 8);
            break;
        }
        g_halDebugCursorX = x;
    }
    g_halDebugCursorY += 8;
    g_halDebugCursorX = 0x10;
}
RE_HOOK(0x00422A60, hal_DebugPrint);

// Append the queued characters to a display list: render state, the font material, then one quad op (0x40) per known
// character (letters are upper-cased; unknown characters are skipped), and clear the queue. The cursor goes back to
// (16, 16) either way. Returns the new end of the list.
u8* __fastcall hal_EmitDebugText(u8* dl)
{
    if (g_halDebugCharCount) {
        g_halRenderModeFog = -1.0f;
        u8* p = hal_EmitRenderMode(dl, HALOBJ_POINTFILTER | HALOBJ_NOFOG | HALOBJ_FIXEDDEPTH, NULL);
        p = DLReserve(p, 4);
        p[0] = DLOP_SORT_PASS;
        p[1] = 0;
        p = hal_EmitMaterial(p + 4, g_halDebugFontMaterial, 0);
        p = hal_EmitBlendOpaque(p, HALOBJ_POINTFILTER | HALOBJ_NOFOG | HALOBJ_FIXEDDEPTH, g_halDebugFontMaterial, 0);
        p = DLReserve(p, 4);
        p[0] = DLOP_CULL;
        p[1] = 0;
        p = DLReserve(p + 4, 4);
        p[0] = DLOP_DEPTH;
        p[1] = 0;
        p[2] = 0;
        dl = p + 4;
        for (s16 i = 0; i < g_halDebugCharCount; i++) {
            char c = g_halDebugChars[i].c;
            if (c >= 'a' && c <= 'z')
                c -= 0x20;
            const char* hit = strchr(g_halDebugCharset, c);
            if (!hit)
                continue;
            s32 idx = (s8)(hit - g_halDebugCharset);
            f32 u0 = (f32)(idx % 21 * 8) / (g_halDebugFontW - 1);
            f32 v0 = (f32)(idx / 21 * 7) / (g_halDebugFontH - 1);
            u0 = hal_Rounded(u0);
            v0 = hal_Rounded(v0);
            dl = DLReserve(dl, 0x28);
            dl[0] = DLOP_RECT2D;
            *(f32*)(dl + 0x04) = (f32)g_halDebugChars[i].x;
            *(f32*)(dl + 0x08) = (f32)g_halDebugChars[i].y;
            *(f32*)(dl + 0x0c) = (f32)(g_halDebugChars[i].x + 8);
            *(f32*)(dl + 0x10) = (f32)(g_halDebugChars[i].y + 7);
            *(f32*)(dl + 0x14) = u0;
            *(f32*)(dl + 0x18) = v0;
            *(f32*)(dl + 0x1c) = 8.0f / g_halDebugFontW + u0;
            *(f32*)(dl + 0x20) = 7.0f / g_halDebugFontH + v0;
            dl[0x24] = dl[0x25] = dl[0x26] = dl[0x27] = 0xff;
            dl += 0x28;
        }
        g_halDebugCharCount = 0;
    }
    g_halDebugCursorX = 0x10;
    g_halDebugCursorY = 0x10;
    return dl;
}
RE_HOOK(0x00422670, hal_EmitDebugText);

// ---- Screen capture ----

// One colour channel of a packed pixel widened to 8 bits by bit replication (e.g. 5 bits: v << 3 | v >> 2).
// Shift counts are used unclamped, as the x86 byte shifts in the original do.
static u8 ExpandChannel(u32 px, u8 shift, u8 bits)
{
    u8 mask = (u8)((1u << bits) - 1);
    u8 up = (u8)(8 - bits);
    u8 down = (u8)(bits - up);
    u8 v = (u8)(px >> shift) & mask;
    return (u8)(((u32)v << (up & 31)) | ((u32)v >> (down & 31)));
}

// 0040D920: grab the back buffer as a tightly packed RGB24 image (mallocs *outPixels, g_halWidth * modeHeight * 3
// bytes) for screenshots. Handles 15/16/24/32 bit buffers using the pixel format reported by the lock. Returns 0 when
// the app is inactive, the lock fails or the allocation fails.
u8 __fastcall hal_CaptureScreen(u8** outPixels, u16* outW, u16* outH, u8* outBpp)
{
    if (!g_AppActive)
        return 0;
    HalFrameBufferInfo fb;
    if (!hal_LockFrameBuffer(0x80, &fb))
        return 0;
    u8* dst = gsys_malloc((u32)(g_halModeHeight * g_halWidth * 3), 0);
    *outPixels = dst;
    if (!dst) {
        hal_UnlockFrameBuffer();
        return 0;
    }
    *outW = fb.width;
    *outH = fb.height;
    *outBpp = 0x18;
    u8* row = fb.pixels;
    u32 px = 0;
    for (u32 y = 0; y < fb.height; y++) {
        u8* src = row;
        for (u32 x = 0; x < fb.width; x++) {
            switch (fb.bpp) {
            case 0xf:
            case 0x10:
                px = *(u16*)src;
                src += 2;
                break;
            case 0x18:
                px = *(u32*)src;
                src += 3;
                break;
            case 0x20:
                px = *(u32*)src;
                src += 4;
                break;
            default:
                break;
            }
            *dst++ = ExpandChannel(px, fb.rShift, fb.rBits);
            *dst++ = ExpandChannel(px, fb.gShift, fb.gBits);
            *dst++ = ExpandChannel(px, fb.bShift, fb.bBits);
        }
        row += fb.pitch;
    }
    hal_UnlockFrameBuffer();
    hal_FBLockRelease();
    hal_RenderUnlock();
    return 1;
}
RE_HOOK(0x0040D920, hal_CaptureScreen);
