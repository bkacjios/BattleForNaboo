// gsys/gsys_ff.c: force feedback effect slots on top of DirectInput 5 effects.
// 16 slots (12 bytes: persistent, id, data); ids are increasing serials.
#include "re/hook.h"
#include "gsys/base.h"
#include "gsys/input.h"

#include <stddef.h>
#include <windows.h>

#define g_FFDisabled     RE_GLOBAL(0x0057E428, u8)
#define g_JoystickCount  RE_GLOBAL(0x0057E429, u8)
RE_VAR_DEF(0x0057A900, 0xC0, GsysFFEffectSlot[16], g_FFEffects);
#define g_FFEffectSerial RE_GLOBAL(0x0053C520, s32)
#define FF_SLOTS 16
RE_CHECK_LAYOUT32(offsetof(GsysJoystick, objects.ffAvailable) == 0x4768, "joystick");

// DirectInput DIEFFECT (DX5 layout, 0x34 bytes) and DIPERIODIC.
typedef struct FFDiEffect FFDiEffect;
struct FFDiEffect {
    u32 size, flags, duration, samplePeriod, gain, triggerButton, triggerRepeat;
    u32 axisCount;
    const void* axes;
    const void* direction;
    const void* envelope;
    u32 typeParamsSize;
    void* typeParams;
};
RE_LAYOUT32(FFDiEffect, 0x34);
typedef struct FFDiPeriodic { u32 magnitude; s32 offset; u32 phase; u32 period; } FFDiPeriodic;

// Slots of the vtables of IDirectInputDevice2 and IDirectInputEffect.
enum { DEV2_CREATEEFFECT = 18 };
enum { FX_RELEASE = 2, FX_SETPARAMETERS = 6, FX_STOP = 8, FX_GETSTATUS = 9 };
typedef int (__stdcall *CreateEffectFn)(void* self, const void* guid, const FFDiEffect* eff, void** out, void* outer);
typedef int (__stdcall *SetParametersFn)(void* self, const FFDiEffect* eff, u32 flags);
typedef int (__stdcall *StatusFn)(void* self, u32* status);
typedef int (__stdcall *VoidFn)(void* self);
#define VT(obj, slot) (*(void***)(obj))[slot]

// First free slot (assigns a new serial id), -1 if full.
int __cdecl gsys_FFAllocEffectSlot(void)
{
    for (int i = 0; i < FF_SLOTS; i++) {
        if (g_FFEffects[i].id == -1) {
            g_FFEffectSerial++;
            if (g_FFEffectSerial == -1)
                g_FFEffectSerial = 0;
            g_FFEffects[i].id = g_FFEffectSerial;
            return i;
        }
    }
    return -1;
}
RE_HOOK(0x00424920, gsys_FFAllocEffectSlot);

// Free every slot with this id.
void __fastcall gsys_FFFreeEffectSlot(int id)
{
    for (int i = 0; i < FF_SLOTS; i++) {
        if (g_FFEffects[i].id == id) {
            if (g_FFEffects[i].data != NULL)
                gsys_free(g_FFEffects[i].data);
            g_FFEffects[i].id = -1;
        }
    }
}
RE_HOOK(0x00424990, gsys_FFFreeEffectSlot);

// Create the default periodic effect on a device (ecx = IDirectInputDevice2*).
u8 __fastcall gsys_FFCreateDefaultEffect(void* device2, void** outEffect)
{
    if (device2 == NULL)
        return 0;
    FFDiPeriodic periodic = { 4000, 0, 0, 50000 };
    FFDiEffect eff = {};
    eff.size = sizeof(FFDiEffect);
    eff.flags = 0x22;
    eff.duration = 20000;
    eff.samplePeriod = 0;
    eff.gain = 10000;
    eff.triggerButton = 0xffffffff;
    eff.axisCount = 2;
    eff.axes = ((const void*)(RE_ADDR(0x0051FB18)));
    eff.direction = ((const void*)(RE_ADDR(0x0051FB20)));
    eff.envelope = NULL;
    eff.typeParamsSize = 0x10;
    eff.typeParams = &periodic;
    int hr = ((CreateEffectFn)(VT(device2, DEV2_CREATEEFFECT)))(device2, ((const void*)(RE_ADDR(0x0051A2A0))),
                                                                 &eff, outEffect, NULL);
    return hr == 0 ? 1 : 0;
}
RE_HOOK(0x004249D0, gsys_FFCreateDefaultEffect);

// Start the joystick's default effect for params[0] ms; returns an effect id or -1.
// Quirk: the 12 byte data block leaks when no slot is free.
int __fastcall gsys_FFPlayEffect(u8 joystick, u16* params)
{
    if (joystick < g_JoystickCount && g_Joysticks[joystick].objects.ffAvailable != 0 && g_FFDisabled == 0) {
        GsysFFEffectData* data = ((GsysFFEffectData*)(gsys_malloc(sizeof(GsysFFEffectData), 0)));
        if (data != NULL) {
            int slot = gsys_FFAllocEffectSlot();
            if (slot != -1) {
                g_FFEffects[slot].persistent = 0;
                g_FFEffects[slot].data = data;
                data->params = params;
                data->device2 = g_Joysticks[joystick].device2;
                data->joystick = joystick;
                FFDiEffect eff = {};
                eff.size = sizeof(FFDiEffect);
                eff.flags = 0x22;
                eff.duration = (u32)data->params[0] * 1000;
                void* fx = g_Joysticks[joystick].objects.ffEffect;
                if (((SetParametersFn)(VT(fx, FX_SETPARAMETERS)))(fx, &eff, 0x20000001) == 0)
                    return g_FFEffects[slot].id;
                gsys_FFFreeEffectSlot(g_FFEffects[slot].id);
            }
#ifdef RE_FIXES
            else
                gsys_free(data);
#endif
        }
    }
    return -1;
}
RE_HOOK(0x00424AB0, gsys_FFPlayEffect);

// Stop the DI effect behind a slot if it is still playing.
static void StopSlotEffect(GsysFFEffectData* data)
{
    void* fx = g_Joysticks[data->joystick].objects.ffEffect;
    u32 status;
    if (((StatusFn)(VT(fx, FX_GETSTATUS)))(fx, &status) == 0 && (status & 1)) {
        fx = g_Joysticks[data->joystick].objects.ffEffect;
        ((VoidFn)(VT(fx, FX_STOP)))(fx);
    }
}

u8 __fastcall gsys_FFStopEffect(int id)
{
    if (id != -1 && g_FFDisabled == 0) {
        for (int i = 0; i < FF_SLOTS; i++) {
            if (g_FFEffects[i].id == id) {
                StopSlotEffect(g_FFEffects[i].data);
                gsys_FFFreeEffectSlot(id);
                return 1;
            }
        }
    }
    return 0;
}
RE_HOOK(0x00424BF0, gsys_FFStopEffect);

u8 __fastcall gsys_FFIsEffectValid(int id)
{
    if (g_FFDisabled == 0) {
        for (int i = 0; i < FF_SLOTS; i++) {
            if (g_FFEffects[i].id == id)
                return 1;
        }
    }
    return 0;
}
RE_HOOK(0x00424CC0, gsys_FFIsEffectValid);

// Stop and free every non-persistent effect.
void __fastcall gsys_FFStopAll(u32 unused)
{
    (void)unused;
    if (g_FFDisabled != 0)
        return;
    for (int i = 0; i < FF_SLOTS; i++) {
        if (g_FFEffects[i].id != -1 && g_FFEffects[i].persistent == 0) {
            StopSlotEffect(g_FFEffects[i].data);
            gsys_FFFreeEffectSlot(g_FFEffects[i].id);
        }
    }
}
RE_HOOK(0x00424D20, gsys_FFStopAll);

// Free non-persistent effects that finished playing.
void __fastcall gsys_FFReapFinished(u32 unused)
{
    (void)unused;
    for (int i = 0; i < FF_SLOTS; i++) {
        if (g_FFEffects[i].id != -1 && g_FFEffects[i].persistent == 0) {
            void* fx = g_Joysticks[g_FFEffects[i].data->joystick].objects.ffEffect;
            u32 status;
            if (((StatusFn)(VT(fx, FX_GETSTATUS)))(fx, &status) == 0 && (status & 1) == 0)
                gsys_FFFreeEffectSlot(g_FFEffects[i].id);
        }
    }
}
RE_HOOK(0x00424F30, gsys_FFReapFinished);

// Release() the default effect.
void __fastcall gsys_FFReleaseDefaultEffect(u32 unused, GsysJoystickObjects* objects)
{
    (void)unused;
    if (objects->ffAvailable != 0) {
        void* fx = objects->ffEffect;
        ((VoidFn)(VT(fx, FX_RELEASE)))(fx);
    }
}
RE_HOOK(0x00425400, gsys_FFReleaseDefaultEffect);

// Clear the slot table and the input table.
void __cdecl gsys_InitFFEffects(void)
{
    g_FFEffectSerial = 0;
    for (int i = 0; i < FF_SLOTS; i++)
        g_FFEffects[i].id = -1;
    gsys_ResetInputTable();
}
RE_HOOK(0x00425430, gsys_InitFFEffects);

// Stop everything that is not persistent.
void __cdecl gsys_FFShutdown(void)
{
    for (int i = 0; i < FF_SLOTS; i++) {
        if (g_FFEffects[i].id != -1 && g_FFEffects[i].persistent == 0)
            gsys_FFStopEffect(g_FFEffects[i].id);
    }
}
RE_HOOK(0x00425470, gsys_FFShutdown);

u8 __cdecl gsys_FFStub_424d00(void)
{
    return 1;
}
RE_HOOK(0x00424D00, gsys_FFStub_424d00);

// As gsys_FFIsEffectValid, and -1 is never valid.
u8 __fastcall gsys_FFIsEffectActive(int id)
{
    return id != -1 && gsys_FFIsEffectValid(id);
}
RE_HOOK(0x00424EF0, gsys_FFIsEffectActive);
