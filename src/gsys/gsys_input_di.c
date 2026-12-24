// gsys/gsys_input_di.c: DirectInput device code of the gsys layer: mouse, keyboard,
// joysticks, InitInput/ShutdownInput.
//
// The original talks to DirectInput 3/5 through raw vtable calls; the same is done here
// (IDirectInput/IDirectInputDevice are COM objects whose vtable slot is offset / 4).
#include "re/hook.h"
#include "gsys/base.h"
#include "gsys/input.h"
#include "dx_glue/windowed.h"
#ifdef RE_SDL
#include "sdl/input.h"
#endif

#include <string.h>
#include <windows.h>

// ---- COM helpers (all stdcall; every argument has the size of a pointer) -------------------------
#define VT(o) (*(void***)(o))
static inline s32 com0(void* o, int slot) { return ((s32(__stdcall*)(void*))VT(o)[slot])(o); }
static inline s32 com1(void* o, int slot, uintptr_t a) { return ((s32(__stdcall*)(void*, uintptr_t))VT(o)[slot])(o, a); }
static inline s32 com2(void* o, int slot, uintptr_t a, uintptr_t b)
{
    return ((s32(__stdcall*)(void*, uintptr_t, uintptr_t))VT(o)[slot])(o, a, b);
}
static inline s32 com3(void* o, int slot, uintptr_t a, uintptr_t b, uintptr_t c)
{
    return ((s32(__stdcall*)(void*, uintptr_t, uintptr_t, uintptr_t))VT(o)[slot])(o, a, b, c);
}
static inline s32 com4(void* o, int slot, uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
    return ((s32(__stdcall*)(void*, uintptr_t, uintptr_t, uintptr_t, uintptr_t))VT(o)[slot])(o, a, b, c, d);
}
// The import stub.
RE_FUNC(0x004F3FE0, s32, __stdcall, DirectInputCreateA_, (void* hinst, u32 version, void** out, void* outer));
#define ADDR(a) ((uintptr_t)(a))
// Vtable slots (offset / 4). IDirectInput: 2 Release, 3 CreateDevice, 4 EnumDevices.
// IDirectInputDevice: 0 QueryInterface, 2 Release, 3 GetCapabilities, 6 SetProperty, 7 Acquire,
// 9 GetDeviceState, 11 SetDataFormat, 13 SetCooperativeLevel, 15 GetDeviceInfo, 19 EnumObjects;
// IDirectInputDevice2: 25 Poll.
enum { DI_RELEASE = 2, DI_CREATEDEVICE = 3, DI_ENUMDEVICES = 4 };
enum { DEV_QI = 0, DEV_RELEASE = 2, DEV_GETCAPS = 3, DEV_SETPROP = 6, DEV_ACQUIRE = 7, DEV_GETSTATE = 9,
       DEV_SETFORMAT = 11, DEV_SETCOOP = 13, DEV_GETINFO = 15, DEV_ENUMOBJECTS = 0x4c / 4, DEV2_POLL = 0x64 / 4 };

// ---- globals --------------------------------------------------------------
RE_VAR(0x005FB848, void*, g_hMainWnd);
RE_VAR(0x005FB840, void*, g_hInstance);
#define g_OsType            RE_GLOBAL(0x005FB86C, u8)
RE_VAR(0x005F52A4, AppDescriptor*, g_AppDesc);
RE_VAR(0x0057E420, void*, g_DirectInput);
RE_VAR_DEF(0x0057E420, 4, void*, g_DirectInput);
#define g_DirectInputVersion RE_GLOBAL(0x0057E424, u32)
#define g_FFDisabled        RE_GLOBAL(0x0057E428, u8)
#define g_JoystickCount     RE_GLOBAL(0x0057E429, u8)
RE_VAR_DEF(0x0057E42C, 0x11DD0, GsysJoystick[4], g_Joysticks);
RE_VAR(0x0053C928, GsysJoystickObjects*, g_EnumJoystickObjects);
RE_VAR_DEF(0x0053C928, 4, GsysJoystickObjects*, g_EnumJoystickObjects);
RE_VAR(0x0053CB30, GsysJoystickState*, g_JoystickStateBuf);
RE_VAR_DEF(0x0053CB30, 4, GsysJoystickState*, g_JoystickStateBuf);
RE_VAR(0x0053CB34, GsysMouseState*, g_MouseStateBuf);
RE_VAR_DEF(0x0053CB34, 4, GsysMouseState*, g_MouseStateBuf);
RE_VAR(0x0053CB3C, GsysKeyboardState*, g_KeyboardStateBuf);
RE_VAR_DEF(0x0053CB3C, 4, GsysKeyboardState*, g_KeyboardStateBuf);
#define g_KeyCharCS         RE_GLOBAL(0x0053C508, CRITICAL_SECTION)
#define g_KeyCharQueue      RE_ARRAY(0x0053C930, GsysKeyChar)
#define g_KeyCharCount      RE_GLOBAL(0x0053CB38, u8)
#define g_KeyCharQueueEnabled RE_GLOBAL(0x0053CB40, u8)

RE_VAR(0x00590434, void*, g_MouseDevice);
RE_VAR_DEF(0x00590434, 4, void*, g_MouseDevice);
#define g_MouseInstance     RE_GLOBAL(0x00590438, GsysDiInstance)
#define g_MouseAcquired     RE_GLOBAL(0x00590668, u8)
#define g_MouseLost         RE_GLOBAL(0x00590669, u8)
#define g_MouseCaps         RE_GLOBAL(0x0059066C, GsysDiCaps)
RE_VAR(0x005901FC, void*, g_KeyboardDevice);
RE_VAR_DEF(0x005901FC, 4, void*, g_KeyboardDevice);
#define g_KeyboardInstance  RE_GLOBAL(0x00590200, GsysDiInstance)
#define g_KeyboardAcquired  RE_GLOBAL(0x00590430, u8)
#define g_KeyboardLost      RE_GLOBAL(0x00590431, u8)

// EXE data: GUIDs, data formats, log strings
#define GUID_SYSMOUSE       RE_ADDR(0x0051A200)
#define GUID_SYSKEYBOARD    RE_ADDR(0x0051A210)
#define IID_DEVICE2         RE_ADDR(0x0051A0E0)
#ifdef RE_STANDALONE        // the tables of the EXE's are in its code
extern const u8 c_dfDIMouse[], c_dfDIKeyboard[], c_dfDIJoystick[];     // DIDATAFORMAT, from the SDK
#define DF_MOUSE            (uintptr_t)c_dfDIMouse
#define DF_KEYBOARD         (uintptr_t)c_dfDIKeyboard
#define DF_JOYSTICK         (uintptr_t)c_dfDIJoystick
#else
#define DF_MOUSE            RE_ADDR(0x0051C474)
#define DF_KEYBOARD         RE_ADDR(0x0051C48C)
#define DF_JOYSTICK         RE_ADDR(0x0051C45C)
#endif


#ifdef RE_ENHANCEMENTS
#define ACQUIRED(hr) ((s32)(hr) >= 0)           // also S_FALSE, "already acquired": Unfocused can end without the device being lost
#else
#define ACQUIRED(hr) ((hr) == 0)
#endif
u8 __cdecl gsys_AcquireMouse(void);
u8 __cdecl gsys_AcquireKeyboard(void);


#ifdef RE_ENHANCEMENTS
// The game runs on without the focus (dx_glue/windowed.c). The devices report nothing then, so that a key held while switching
// away does not stay down. In a mission the mouse is the game's; elsewhere only over the
// picture, so that it can be used to move the window.
static int Unfocused(int mouse)
{
    s32 x, y, w, h;
    int inside;
    return windowed_Enabled() && (GetForegroundWindow() != (HWND)g_hMainWnd || (mouse && !windowed_MouseCaptured() &&
                                       (!windowed_CursorPos(&x, &y, &w, &h, &inside) || !inside)));
}
#endif

// ======================= mouse ==============================================
void __cdecl gsys_InitMouse(void)
{
    g_MouseAcquired = 0;
    g_MouseStateBuf = 0;
    if (com3(g_DirectInput, DI_CREATEDEVICE, GUID_SYSMOUSE, ADDR(&g_MouseDevice), 0) < 0)
        return;
    if (com1(g_MouseDevice, DEV_SETFORMAT, DF_MOUSE) < 0)
        return;
    if (com2(g_MouseDevice, DEV_SETCOOP, ADDR(g_hMainWnd), 6) < 0)
        return;
    g_MouseInstance.size = sizeof(GsysDiInstance);
    if (com1(g_MouseDevice, DEV_GETINFO, ADDR(&g_MouseInstance)) < 0)
        return;
    g_MouseCaps.size = sizeof(GsysDiCaps);
    if (com1(g_MouseDevice, DEV_GETCAPS, ADDR(&g_MouseCaps)) < 0)
        return;
    g_MouseAcquired = 1;
    g_MouseLost = 1;
    gsys_LogLine("Mouse detected and initialized.");
}
RE_HOOK(0x00425E50, gsys_InitMouse);

void __cdecl gsys_ShutdownMouse(void) { com0(g_MouseDevice, DEV_RELEASE); }
RE_HOOK(0x00425F30, gsys_ShutdownMouse);

u8 __cdecl gsys_AcquireMouse(void) { return ACQUIRED(com0(g_MouseDevice, DEV_ACQUIRE)); }
RE_HOOK(0x00426040, gsys_AcquireMouse);

// DIMOUSESTATE -> GsysMouseState (delta, wheel, 4 button bits).
u8 __cdecl gsys_PollMouse(void)
{
    if (g_MouseStateBuf == 0)
        return 1;
    g_MouseStateBuf->valid = 0;
    if (g_MouseAcquired == 0)
        return 1;
#ifdef RE_ENHANCEMENTS
    if (Unfocused(1)) {
        g_MouseStateBuf->dx = g_MouseStateBuf->dy = g_MouseStateBuf->dz = 0;
        g_MouseStateBuf->buttons = 0;
        g_MouseLost = 1;
        return 1;
    }
#endif
    if (g_MouseLost != 0) {
        g_MouseLost = gsys_AcquireMouse() == 0;
        if (g_MouseLost)
            return 1;
    }
    struct {
        s32 lX, lY, lZ;
        u8 buttons[4];
    } st;
    if (com2(g_MouseDevice, DEV_GETSTATE, 0x10, ADDR(&st)) != 0) {
        g_MouseLost = gsys_AcquireMouse() == 0;
        return 1;
    }
    g_MouseStateBuf->dx = st.lX;
    g_MouseStateBuf->dy = st.lY;
    g_MouseStateBuf->dz = st.lZ;
    g_MouseStateBuf->buttons = 0;
    for (u32 i = 0; i < 4; i++) {
        if (st.buttons[i] & 0x80)
            g_MouseStateBuf->buttons |= (u8)(1u << i);
    }
    g_MouseStateBuf->valid = 1;
    return 1;
}
RE_HOOK(0x00425F50, gsys_PollMouse);

void __fastcall gsys_GetMouseInfo(GsysMouseInfo* out)
{
    if (!g_MouseAcquired) {
        out->present = 0;
        return;
    }
    s32 v = (s8)(g_MouseInstance.devType >> 8);
    switch (v) {
    case 1: out->subType = 0xff; break;
    case 2: out->subType = 0; break;
    case 3: out->subType = 1; break;
    case 4: out->subType = 2; break;
    case 5: out->subType = 3; break;
    default: break;
    }
    strncpy(out->name, g_MouseInstance.productName, 0xff);
    out->nul = 0;
    out->buttons = g_MouseCaps.buttons;
    out->present = 1;
}
RE_HOOK(0x00426070, gsys_GetMouseInfo);

// ======================= keyboard ===========================================
void __cdecl gsys_InitKeyboard(void)
{
    g_KeyboardAcquired = 0;
    g_KeyboardStateBuf = 0;
    if (com3(g_DirectInput, DI_CREATEDEVICE, GUID_SYSKEYBOARD, ADDR(&g_KeyboardDevice), 0) < 0)
        return;
    if (com1(g_KeyboardDevice, DEV_SETFORMAT, DF_KEYBOARD) < 0)
        return;
    if (com2(g_KeyboardDevice, DEV_SETCOOP, ADDR(g_hMainWnd), 6) < 0)
        return;
    g_KeyboardInstance.size = sizeof(GsysDiInstance);
    if (com1(g_KeyboardDevice, DEV_GETINFO, ADDR(&g_KeyboardInstance)) < 0)
        return;
    g_KeyboardAcquired = 1;
    g_KeyboardLost = 1;
    InitializeCriticalSection(&g_KeyCharCS);
    g_KeyCharCount = 0;
    g_KeyCharQueueEnabled = 1;
    gsys_LogLine("Keyboard detected and initialized.");
}
RE_HOOK(0x00426130, gsys_InitKeyboard);

void __cdecl gsys_ShutdownKeyboard(void) { com0(g_KeyboardDevice, DEV_RELEASE); }
RE_HOOK(0x00426210, gsys_ShutdownKeyboard);

u8 __cdecl gsys_AcquireKeyboard(void) { return ACQUIRED(com0(g_KeyboardDevice, DEV_ACQUIRE)); }
RE_HOOK(0x004263C0, gsys_AcquireKeyboard);

// Immediate key states plus the characters queued by gsys_QueueKeyChar.
u8 __cdecl gsys_PollKeyboard(void)
{
    u8 keys[256];
    GsysKeyboardState* kb = g_KeyboardStateBuf;
    if (kb == 0)
        return 1;
    kb->valid = 0;
    if (g_KeyboardAcquired == 0)
        return 1;
#ifdef RE_ENHANCEMENTS
    if (Unfocused(0)) {
        memset(kb->keys, 0, sizeof kb->keys);
        kb->charCount = 0;
        g_KeyboardLost = 1;
        return 1;
    }
#endif
    if (g_KeyboardLost != 0) {
        g_KeyboardLost = gsys_AcquireKeyboard() == 0;
        if (g_KeyboardLost)
            return 1;
    }
    if (com2(g_KeyboardDevice, DEV_GETSTATE, 0x100, ADDR(keys)) != 0) {
        g_KeyboardLost = gsys_AcquireKeyboard() == 0;
        return 1;
    }
    for (s32 i = 0; i < 0x100; i++)
        g_KeyboardStateBuf->keys[i] = (keys[i] >> 7) & 1;
    g_KeyboardStateBuf->valid = 1;
    EnterCriticalSection(&g_KeyCharCS);
    g_KeyboardStateBuf->charCount = g_KeyCharCount;
    for (s32 i = 0; i < (s32)g_KeyCharCount; i++) {
        GsysKeyboardState* k = g_KeyboardStateBuf;
        k->chars[i].ch = g_KeyCharQueue[i].ch;
        u16 rel = g_KeyCharQueue[i].released[0] ? 0x200 : 0;
        k->chars[i].scan = rel | g_KeyCharQueue[i].scan;
    }
    g_KeyCharCount = 0;
    LeaveCriticalSection(&g_KeyCharCS);
    return 1;
}
RE_HOOK(0x00426230, gsys_PollKeyboard);

void __fastcall gsys_GetKeyboardInfo(GsysKeyboardInfo* out)
{
    if (!g_KeyboardAcquired) {
        out->present = 0;
        return;
    }
    u32 v = (u32)(s32)(s8)(g_KeyboardInstance.devType >> 8);
    if (v <= 12)
        out->subType = (v == 0) ? 0xff : (u8)(v - 1);
    strncpy(out->name, g_KeyboardInstance.productName, 0xff);
    out->nul = 0;
    out->present = 1;
}
RE_HOOK(0x00426480, gsys_GetKeyboardInfo);

// ======================= joysticks ==========================================
u8 __fastcall gsys_AcquireJoystick(int joystick)
{
    return ACQUIRED(com0(g_Joysticks[joystick].device, DEV_ACQUIRE));
}
RE_HOOK(0x00425CA0, gsys_AcquireJoystick);

void __cdecl gsys_InitJoysticks(void)
{
    g_JoystickCount = 0;
    g_JoystickStateBuf = 0;
    void* cb = (void*)RE_CODE(0x004254B0);   // gsys_EnumJoysticksCb
#ifdef RE_SDL
    // From SDL (sdl/input.c). The callback creates the devices through g_DirectInput, so it is SDL's for that time.
    void* real = g_DirectInput;
    g_DirectInput = sdl_JoystickInput();
    com4(g_DirectInput, DI_ENUMDEVICES, 4, ADDR(cb), 0, 1);
    g_DirectInput = real;
#else
    com4(g_DirectInput, DI_ENUMDEVICES, 4, ADDR(cb), 0, 1);
#endif
}
RE_HOOK(0x00425990, gsys_InitJoysticks);

void __cdecl gsys_ShutdownJoysticks(void)
{
    for (s32 i = 0; i < (s32)g_JoystickCount; i++) {
        gsys_FFReleaseDefaultEffect(0, &g_Joysticks[i].objects);
        com0(g_Joysticks[i].device, DEV_RELEASE);
    }
}
RE_HOOK(0x004259D0, gsys_ShutdownJoysticks);


#ifdef RE_SDL
#define g_InputDevices RE_GLOBAL(0x005423F8, GsysInputDevices)
void __cdecl Ctrl_DetectPovs(void);
void __cdecl Ctrl_SelectRegistryJoystick(void);

// A joystick or pad plugged in or out while the game runs: what the game does at its start, again.
static void RescanJoysticks(void)
{
    if (!sdl_JoysticksChanged())
        return;
    GsysJoystickState* buf = g_JoystickStateBuf;   // gsys_InitJoysticks clears it
    gsys_ShutdownJoysticks();
    gsys_InitJoysticks();
    g_JoystickStateBuf = buf;
    gsys_GetInputDeviceInfo(&g_InputDevices);
    Ctrl_DetectPovs();
    Ctrl_SelectRegistryJoystick();
    gsys_LogPrintf("Joysticks changed: %d now.\n", (u32)g_JoystickCount);
}
#endif

// DIJOYSTATE -> GsysJoystickState[4] (axes only where the device has them).
u8 __cdecl gsys_PollJoysticks(void)
{
#ifdef RE_SDL
    RescanJoysticks();
#endif
    if (g_JoystickStateBuf == 0)
        return 0;
    for (s32 i = 0; i < 4; i++)
        g_JoystickStateBuf[i].valid = 0;
    for (s32 p = 0; p < (s32)g_JoystickCount; p++) {
        GsysJoystick* j = &g_Joysticks[p];
#ifdef RE_ENHANCEMENTS
        if (Unfocused(0))
            continue;
#endif
        if (j->lost) {
            j->lost = (gsys_AcquireJoystick(p) == 0);
            if (j->lost)
                continue;
        }
        if (j->device2)
            com0(j->device2, DEV2_POLL);
        struct {
            s32 lX, lY, lZ, lRx, lRy, lRz;
            s32 slider[2];
            u32 pov[4];
            u8 buttons[32];
        } st;
        if (com2(j->device, DEV_GETSTATE, 0x50, ADDR(&st)) != 0) {
            j->lost = (gsys_AcquireJoystick(p) == 0);
            continue;
        }
        GsysJoystickState* o = &g_JoystickStateBuf[p];
        o->valid = 1;
        o->x = (s16)st.lX;
        o->y = (s16)st.lY;
        o->z = (j->axisMask & JOYAXISF_Z) ? (s16)st.lZ : 0;
        o->rx = (j->axisMask & JOYAXISF_RX) ? (s16)st.lRx : 0;
        o->ry = (j->axisMask & JOYAXISF_RY) ? (s16)st.lRy : 0;
        o->rz = (j->axisMask & JOYAXISF_RZ) ? (s16)st.lRz : 0;
        o->axisMask = j->axisMask;
        for (s32 k = 0; k < 4; k++) {
            if ((st.pov[k] & 0xffff) == 0xffff)
                o->pov[k] = (s16)0xffff;
            else
                o->pov[k] = (s16)(st.pov[k] / 10);
        }
        o->buttons = 0;
        for (s32 b = 0; b < 32; b++) {
            if (st.buttons[b] & 0x80)
                o->buttons |= 1u << b;
        }
    }
    return 1;
}
RE_HOOK(0x00425A20, gsys_PollJoysticks);

void __fastcall gsys_GetJoystickInfo(GsysJoystickInfo* out)
{
    u8 n = 0;
    while (n < g_JoystickCount) {
        GsysJoystick* j = &g_Joysticks[n];
        s32 v = (s8)(j->instance.devType >> 8);
        switch (v) {
        case 1: out->subType = 0xff; break;
        case 2: out->subType = 0; break;
        case 3: out->subType = 1; break;
        case 4: out->subType = 2; break;
        case 5: out->subType = 3; break;
        case 6: out->subType = 4; break;
        case 7: out->subType = 5; break;
        default: break;
        }
        strncpy(out->name, j->instance.productName, 0xff);
        out->nul = 0;
        out->axisMask = j->axisMask;
        out->buttons = j->caps.buttons;
        out->povs = j->caps.povs;
        if (out->povs > 4)
            out->povs = 4;
        out->present = 1;
        out->forceFeedback = (j->caps.flags >> 8) & 1;
        n++;
        out++;
    }
    for (; n < 4; n++, out++)
        out->present = 0;
}
RE_HOOK(0x00425CD0, gsys_GetJoystickInfo);

// DIDEVICEOBJECTINSTANCE callback; fills the per-joystick object table. No bounds check on the copy,
// As in the original.
// Quirk: takes the kind and the flags from the offset, where the type seems meant.
s32 __stdcall gsys_EnumJoystickObjectsCb(const GsysDiObjectInstance* inst, void* ref)
{
    (void)ref;
    GsysJoystickObjects* table = g_EnumJoystickObjects;
    u32 n = table->count;
    if (n < 0x40) {
        s32 ofs = (s8)inst->offset;
        u8 kind;
        switch (ofs) {
        case 1: kind = 1; break;
        case 2: kind = 6; break;
        case 3: kind = 5; break;
        case 4: kind = 2; break;
        case 5: kind = 3; break;
        default: kind = 7; break;
        }
        table->list[n].kind = kind;
    }
    GsysJoystickObject* e = &table->list[n];
    memcpy(e->guid, inst->guid, 16);
    u32 type = inst->offset;
    if (type & 0x4000) e->flags |= 1;
    if (type & 0x0200) e->flags |= 2;
    if (type & 0x0400) e->flags |= 4;
    if (type & 0x1000) e->flags |= 8;
    if (type & 0x2000) e->flags |= 0x10;
    if (type & 0x0800) e->flags |= 0x20;
    strcpy(e->name, inst->name);
    table->count = n + 1;
    return 1;
}
RE_HOOK(0x00424FB0, gsys_EnumJoystickObjectsCb);

// Enumerates the objects of a joystick and creates the default force feedback effect.
void __fastcall gsys_EnumJoystickObjects(void* device2, GsysJoystickObjects* objects)
{
    objects->count = 0;
    objects->ffAvailable = 0;
    if (g_AppDesc->hal.flags & 1)
        return;
    g_EnumJoystickObjects = objects;
    if (com3(device2, DEV_ENUMOBJECTS, RE_CODE(0x00424FB0), ADDR(device2), 0) != 0)
        return;
    if (objects->count == 0)
        return;
    gsys_LogLine("Initializing force feedback...");
    g_FFDisabled = 0;
    objects->ffAvailable = gsys_FFCreateDefaultEffect(device2, &objects->ffEffect);
}
RE_HOOK(0x00425370, gsys_EnumJoystickObjects);

typedef struct DiPropRange { u32 size, headerSize, obj, how; s32 min, max; } DiPropRange;
typedef struct DiPropDword { u32 size, headerSize, obj, how, data; } DiPropDword;

// Sets range +-1024 and dead zone 0x200 for one axis offset; true when both calls succeed.
static int SetAxis(void* dev, u32 ofs)
{
    DiPropRange r = {0x18, 0x10, ofs, 1, -0x400, 0x400};
    DiPropDword d = {0x14, 0x10, ofs, 1, 0x200};
    if (com2(dev, DEV_SETPROP, 4, ADDR(&r)) != 0)
        return 0;
    return com2(dev, DEV_SETPROP, 5, ADDR(&d)) == 0;
}

// DIEnumDevices callback, one call per attached joystick.
s32 __stdcall gsys_EnumJoysticksCb(const GsysDiInstance* devInst, void* ref)
{
    (void)ref;
    if (g_JoystickCount >= 4)
        return 1;
    void* dev = 0;
    void* dev2 = 0;
    if (com3(g_DirectInput, DI_CREATEDEVICE, ADDR(devInst->guid), ADDR(&dev), 0) != 0)
        return 1;
    if (com2(dev, DEV_QI, IID_DEVICE2, ADDR(&dev2)) != 0)
        dev2 = 0;
    GsysJoystick* j = &g_Joysticks[g_JoystickCount];
    if (com1(dev, DEV_SETFORMAT, DF_JOYSTICK) != 0)
        goto fail;
    if (com2(dev2 ? dev2 : dev, DEV_SETCOOP, ADDR(g_hMainWnd), 9) != 0)
        goto fail;
    j->instance.size = sizeof(GsysDiInstance);
    if (com1(dev, DEV_GETINFO, ADDR(&j->instance)) < 0)
        goto fail;
    j->caps.size = sizeof(GsysDiCaps);
    if (com1(dev, DEV_GETCAPS, ADDR(&j->caps)) < 0)
        goto fail;
    if (!SetAxis(dev, 0))   // x, y must succeed
        goto fail;
    if (!SetAxis(dev, 4))
        goto fail;
    u32 mask = JOYAXISF_X | JOYAXISF_Y;
    if (SetAxis(dev, 8))
        mask = JOYAXISF_X | JOYAXISF_Y | JOYAXISF_Z;
    if (SetAxis(dev, 0xc))
        mask |= JOYAXISF_RX;
    if (SetAxis(dev, 0x10))
        mask |= JOYAXISF_RY;
    if (SetAxis(dev, 0x14))
        mask |= JOYAXISF_RZ;
    DiPropDword ac = {0x14, 0x10, 0, 0, (g_AppDesc->hal.flags >> 1) & 1};   // DIPROP_AUTOCENTER
    com2(dev, DEV_SETPROP, 9, ADDR(&ac));
    gsys_LogPrintf("Joystick #%d detected and initialized.\n", (u32)g_JoystickCount);
    j->device = dev;
    j->device2 = dev2;
    j->axisMask = (u16)mask;
    j->lost = 1;
    gsys_EnumJoystickObjects(dev2, &j->objects);
    g_JoystickCount++;
    return 1;
fail:
    com0(dev, DEV_RELEASE);
    return 1;
}
RE_HOOK(0x004254B0, gsys_EnumJoysticksCb);

// ======================= init / shutdown ====================================
// DirectInput 3 on NT, 5 elsewhere.
u8 __cdecl gsys_InitInput(void)
{
    g_DirectInputVersion = (g_OsType == 2) ? 0x300 : 0x500;
    if (DirectInputCreateA_(g_hInstance, g_DirectInputVersion, &g_DirectInput, 0) < 0) {
        gsys_LogLine("*** Failed to initialize DirectInput.");
        g_JoystickCount = 0;
        g_KeyboardAcquired = 0;
        return 0;
    }
    gsys_InitFFEffects();
    gsys_InitKeyboard();
    gsys_InitJoysticks();
    gsys_InitMouse();
    return 1;
}
RE_HOOK(0x00426590, gsys_InitInput);

void __cdecl gsys_ShutdownInput(void)
{
    if (g_OsType == 2)
        return;
    gsys_FFShutdown();
    gsys_ShutdownMouse();
    gsys_ShutdownJoysticks();
    gsys_ShutdownKeyboard();
    com0(g_DirectInput, DI_RELEASE);
}
RE_HOOK(0x00426620, gsys_ShutdownInput);
