// gsys/gsys_input.c: input layer glue.
#include "re/hook.h"
#include "gsys/base.h"
#include "gsys/input.h"

#include <windows.h>

typedef struct GsysInputTableEntry {
    u32 id;                     // -1 = free
    u8 kind;                    // +4 0
    u8 joystick;                // +5
    u8 unk_06[2];
} GsysInputTableEntry;

#define g_InputTable          RE_ARRAY(0x0053C528, GsysInputTableEntry)   // [128]
#define g_InputTableCount     RE_GLOBAL(0x0053C92C, u32)
#define g_KeyCharCS           RE_GLOBAL(0x0053C508, CRITICAL_SECTION)
#define g_KeyCharQueue        RE_ARRAY(0x0053C930, GsysKeyChar)    // 64 entries
#define g_KeyCharCount        RE_GLOBAL(0x0053CB38, u8)
#define g_KeyCharQueueEnabled RE_GLOBAL(0x0053CB40, u8)
#define g_JoystickStateBuf    RE_GLOBAL(0x0053CB30, GsysJoystickState* P32)
#define g_KeyboardStateBuf    RE_GLOBAL(0x0053CB3C, GsysKeyboardState* P32)
#define g_MouseStateBuf       RE_GLOBAL(0x0053CB34, GsysMouseState* P32)
#define g_FFDisabled          RE_GLOBAL(0x0057E428, u8)
#define g_JoystickCount       RE_GLOBAL(0x0057E429, u8)
#define g_Joysticks           RE_ARRAY(0x0057E42C, GsysJoystick)
#define g_FFEffects           RE_ARRAY(0x0057A900, GsysFFEffectSlot)   // 16 slots


// Marks all 128 table entries free.
void __cdecl gsys_ResetInputTable(void)
{
    for (GsysInputTableEntry* e = g_InputTable; e < g_InputTable + 128; e++)
        e->id = 0xffffffff;
    g_InputTableCount = 0;
}
RE_HOOK(0x00424DE0, gsys_ResetInputTable);

// Called from the window procedure; queues up to 64 typed
// Characters for the next gsys_PollKeyboard. `released` is stored in the
// First padding byte of the entry (0x200 in scan marks release elsewhere).
void __fastcall gsys_QueueKeyChar(u32 ch, u16 scan, u8 released)
{
    if (g_KeyCharQueueEnabled == 0)
        return;
    EnterCriticalSection(&g_KeyCharCS);
    if (g_KeyCharCount < 0x40) {
        GsysKeyChar* e = &g_KeyCharQueue[g_KeyCharCount];
        e->ch = ch;
        e->scan = scan;
        e->unk_06[0] = released;
        g_KeyCharCount++;
    }
    LeaveCriticalSection(&g_KeyCharCS);
}
RE_HOOK(0x004263F0, gsys_QueueKeyChar);

// Registers the caller's buffer for one device kind (GSYS_INPUT_*)
// And invalidates it. Kind 1 only clears 24 bytes and returns 0 (kept).
// Joysticks return whether any joystick exists.
u8 __fastcall gsys_SetInputBuffer(u8 kind, void* buffer)
{
    switch (kind) {
    case GSYS_INPUT_PADS: {
        u32* p = (u32*)buffer;
        for (int i = 0; i < 6; i++)
            p[i] = 0;
        u8* b = (u8*)buffer + 4;
        for (int i = 0; i < 4; i++, b += 6)
            *b = 0;
        break;
    }
    case GSYS_INPUT_JOYSTICK:
        g_JoystickStateBuf = (GsysJoystickState*)buffer;
        for (int i = 0; i < 4; i++)
            g_JoystickStateBuf[i].valid = 0;
        return g_JoystickCount != 0;
    case GSYS_INPUT_KEYBOARD:
        g_KeyboardStateBuf = (GsysKeyboardState*)buffer;
        g_KeyboardStateBuf->valid = 0;
        return 1;
    case GSYS_INPUT_MOUSE:
        g_MouseStateBuf = (GsysMouseState*)buffer;
        g_MouseStateBuf->valid = 0;
        return 1;
    }
    return 0;
}
RE_HOOK(0x00426660, gsys_SetInputBuffer);

// Polls joysticks, keyboard, mouse in that order; stops at the first failure.
u8 __cdecl gsys_PollInput(void)
{
    gsys_FFReapFinished(0);
    if (!gsys_PollJoysticks())
        return 0;
    if (!gsys_PollKeyboard())
        return 0;
    u8 ok = gsys_PollMouse() != 0;
    return ok;
}
RE_HOOK(0x00426720, gsys_PollInput);

u8 __fastcall gsys_GetInputDeviceInfo(GsysInputDevices* out)
{
    gsys_GetMouseInfo(&out->mouse);
    gsys_GetJoystickInfo(out->joysticks);
    gsys_GetKeyboardInfo(&out->keyboard);
    return 1;
}
RE_HOOK(0x00426760, gsys_GetInputDeviceInfo);

// Stops every non-persistent force feedback effect.
void __cdecl gsys_FFStopAllEffects(void)
{
    for (int i = 0; i < 16; i++) {
        if (g_FFEffects[i].id != -1 && g_FFEffects[i].persistent == 0)
            gsys_FFStopEffect(g_FFEffects[i].id);
    }
}
RE_HOOK(0x004267D0, gsys_FFStopAllEffects);

// Disabling stops all running effects first.
u8 __fastcall gsys_FFSetDisabled(u8 disabled)
{
    if (g_FFDisabled == 0 && disabled != 0)
        gsys_FFStopAllEffects();
    g_FFDisabled = disabled;
    return 1;
}
RE_HOOK(0x004267A0, gsys_FFSetDisabled);

// Finds a free entry of the input table, fills it and frees it again: always -1.
int __fastcall gsys_InputTableAdd(u32 unused, u8 kind, u8 joystick)
{
    (void)unused;
    if (joystick < g_JoystickCount && kind == 0) {
        int i = 0;
        while (i < 128 && g_InputTable[i].id != 0xffffffff)
            i++;
        if (i != 128) {
            GsysInputTableEntry* e = &g_InputTable[i];
            e->id = g_InputTableCount;
            g_InputTableCount++;
            if (g_InputTableCount == 0xffffffff)
                g_InputTableCount = 0;
            e->kind = 0;
            e->joystick = joystick;
            e->id = 0xffffffff;
        }
    }
    return -1;
}
RE_HOOK(0x00424E10, gsys_InputTableAdd);

void __cdecl gsys_InputStub_424eb0(void) {}
RE_HOOK(0x00424EB0, gsys_InputStub_424eb0);

int __cdecl gsys_InputStub_424ed0(void)
{
    return -1;
}
RE_HOOK(0x00424ED0, gsys_InputStub_424ed0);

u8 __cdecl gsys_GetJoystickCount(void)
{
    return g_JoystickCount;
}
RE_HOOK(0x00426810, gsys_GetJoystickCount);

// The DIDEVICEINSTANCE of a joystick, NULL if there is none.
void* __fastcall gsys_GetJoystickInstance(u8 joystick)
{
    if (joystick < GSYS_MAX_JOYSTICKS && joystick < g_JoystickCount)
        return &g_Joysticks[joystick].instance;
    return NULL;
}
RE_HOOK(0x00426830, gsys_GetJoystickInstance);
