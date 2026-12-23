// Input: DirectInput keyboard, mouse, joysticks and force feedback (gsys_input.c, gsys_input_di.c, gsys_ff.c).
// ghidra: 11
#pragma once
#include "gsys/gsys.h"

/* Input buffer kinds for gsys_SetInputBuffer. The caller owns the buffer; gsys_PollInput
 * fills it every frame. */
typedef enum GsysInputKind {
    GSYS_INPUT_PADS              = 1, /* only cleared (24 bytes) */
    GSYS_INPUT_JOYSTICK          = 2, /* GsysJoystickState[4] */
    GSYS_INPUT_KEYBOARD          = 3, /* GsysKeyboardState */
    GSYS_INPUT_MOUSE             = 4 /* GsysMouseState */
} GsysInputKind;

typedef enum GsysLimits {
    GSYS_MAX_JOYSTICKS           = 4
} GsysLimits;

typedef struct GsysJoystickState {
    u32 buttons;        /* +0x00 bit n = DIJOYSTATE.rgbButtons[n] & 0x80 (32 buttons) */
    s16 x;              /* +0x04 */
    s16 y;              /* +0x06 */
    s16 z;              /* +0x08 0 if the axis is absent */
    s16 rx;             /* +0x0a */
    s16 ry;             /* +0x0c */
    s16 rz;             /* +0x0e */
    u16 axisMask;       /* +0x10 GsysJoystick.axisMask */
    s16 pov[4];         /* +0x12 degrees (DI hundredths / 10), -1 = centred */
    u8  valid;          /* +0x1a */
    u8  unk_1b;
} GsysJoystickState;    /* 0x1c */

typedef struct GsysKeyChar {
    u32 ch;             /* +0x00 character (ToAscii result) */
    u16 scan;           /* +0x04 DirectInput scan code; 0x200 set = key released [I] */
    u8  unk_06[2];
} GsysKeyChar;

typedef struct GsysKeyboardState {
    u8          valid;          /* +0x000 */
    u8          keys[256];      /* +0x001 1 = down, indexed by DIK_ scan code */
    u8          charCount;      /* +0x101 typed characters since last poll */
    u8          unk_102[2];
    GsysKeyChar chars[64];      /* +0x104 queued by gsys_QueueKeyChar */
} GsysKeyboardState;            /* 0x304 */

typedef struct GsysMouseState {
    s32 dx;             /* +0x00 DIMOUSESTATE.lX */
    s32 dy;             /* +0x04 */
    s32 dz;             /* +0x08 wheel */
    u8  buttons;        /* +0x0c bit n = button n down */
    u8  valid;          /* +0x0d */
    u8  unk_0e[2];
} GsysMouseState;

/* Device descriptions for the options screens (gsys_GetInputDeviceInfo). */
typedef struct GsysJoystickInfo {
    u8   present;       /* +0x000 */
    u8   subType;       /* +0x001 DIDEVTYPEJOYSTICK_* mapped: 0xff unknown, 0 traditional, 1 flight stick, ... */
    u16  axisMask;      /* +0x002 */
    u8   buttons;       /* +0x004 */
    u8   povs;          /* +0x005 clamped to 4 */
    u8   forceFeedback; /* +0x006 DIDC_FORCEFEEDBACK */
    char name[0xff];    /* +0x007 product name */
    u8   nul;           /* +0x106 */
    u8   unk_107;
} GsysJoystickInfo;     /* 0x108 */

typedef struct GsysKeyboardInfo {
    u8   present;
    u8   subType;
    char name[0xff];
    u8   nul;
} GsysKeyboardInfo;     /* 0x102 */

typedef struct GsysMouseInfo {
    u8   present;
    u8   subType;
    u8   buttons;
    char name[0xff];
    u8   nul;
} GsysMouseInfo;        /* 0x103 */

/* Buttons of an Xbox-style pad, as DirectInput shows it (pc/pad.c). */
typedef enum GsysPadButton {
    PAD_A = 0x1, PAD_B = 0x2, PAD_X = 0x4, PAD_Y = 0x8, PAD_LB = 0x10, PAD_RB = 0x20, PAD_BACK = 0x40, PAD_START = 0x80,
    PAD_LSTICK = 0x100, PAD_RSTICK = 0x200,
    PAD_LT = 0x400, PAD_RT = 0x800,          /* the triggers pulled half way (SDL only; they stay the z axis as well) */
    PAD_UP = 0x1000, PAD_RIGHT = 0x2000, PAD_DOWN = 0x4000, PAD_LEFT = 0x8000   /* Ctrl_GetPovButtons */
} GsysPadButton;

/* Per-joystick DirectInput record, 4 (count g_JoystickCount). */
typedef struct GsysJoystick {
    void * P32 device;       /* +0x0000 IDirectInputDevice* */
    void * P32 device2;      /* +0x0004 IDirectInputDevice2* (Poll, CreateEffect) */
    u8   instance[0x230]; /* +0x0008 DIDEVICEINSTANCEA (DX3 size): dwDevType at +0x24, product name at +0x12c */
    u8   caps[0x2c];    /* +0x0238 DIDEVCAPS: dwFlags +4, dwButtons +0x10, dwPOVs +0x14 */
    u32  objectCount;   /* +0x0264 filled by the EnumObjects callback */
    u8   objects[0x4500]; /* +0x0268 */
    u8   ffAvailable;   /* +0x4768 */
    u8   unk_4769[3];
    void * P32 ffEffect;     /* +0x476c IDirectInputEffect* (default effect) */
    u16  axisMask;      /* +0x4770 bit2 z, bit3 rx, bit4 ry, bit5 rz present */
    u8   lost;          /* +0x4772 1 = needs Acquire */
    u8   unk_4773;
} GsysJoystick;         /* 0x4774 */

/* Force-feedback effect handle table, 16 (ids are increasing serials). */
typedef struct GsysFFEffectData {
    u16  * P32 params;       /* +0x00 params[0] = duration in ms */
    void * P32 device2;      /* +0x04 */
    u8    joystick;     /* +0x08 */
    u8    unk_09[3];
} GsysFFEffectData;

typedef struct GsysFFEffectSlot {
    u8                persistent; /* +0x00 nonzero: not stopped by gsys_FFStopAll */
    u8                unk_01[3];
    s32               id;         /* +0x04 -1 = free */
    GsysFFEffectData * P32 data;       /* +0x08 */
} GsysFFEffectSlot;

/* Filled by gsys_GetInputDeviceInfo. */
typedef struct GsysInputDevices {
    GsysMouseInfo    mouse;          /* +0x000 */
    u8               unk_103;
    GsysJoystickInfo joysticks[4];   /* +0x104 */
    GsysKeyboardInfo keyboard;       /* +0x524 */
} GsysInputDevices;                  /* 0x626 */


// gsys_input.c
void __cdecl gsys_ResetInputTable(void);
void __fastcall gsys_QueueKeyChar(u32 ch, u16 scan, u8 released);
u8 __fastcall gsys_SetInputBuffer(u8 kind, void* buffer);
u8 __cdecl gsys_PollInput(void);
u8 __fastcall gsys_GetInputDeviceInfo(GsysInputDevices* out);
void __cdecl gsys_FFStopAllEffects(void);
u8 __fastcall gsys_FFSetDisabled(u8 disabled);
u8 __cdecl gsys_GetJoystickCount(void);
void* __fastcall gsys_GetJoystickInstance(u8 joystick);

// gsys_input_di.c
void __cdecl gsys_InitMouse(void);
u8 __cdecl gsys_PollMouse(void);
void __fastcall gsys_GetMouseInfo(GsysMouseInfo* out);
void __cdecl gsys_InitKeyboard(void);
u8 __cdecl gsys_PollKeyboard(void);
void __fastcall gsys_GetKeyboardInfo(GsysKeyboardInfo* out);
u8 __fastcall gsys_AcquireJoystick(int joystick);
void __cdecl gsys_InitJoysticks(void);
void __cdecl gsys_ShutdownJoysticks(void);
u8 __cdecl gsys_PollJoysticks(void);
void __fastcall gsys_GetJoystickInfo(GsysJoystickInfo* out);
s32 __stdcall gsys_EnumJoystickObjectsCb(u8* inst, void* ref);
void __fastcall gsys_EnumJoystickObjects(void* device2, u32* objects);
s32 __stdcall gsys_EnumJoysticksCb(u8* devInst, void* ref);
u8 __cdecl gsys_InitInput(void);
void __cdecl gsys_ShutdownInput(void);
void __cdecl gsys_ShutdownMouse(void);
u8 __cdecl gsys_AcquireMouse(void);
void __cdecl gsys_ShutdownKeyboard(void);
u8 __cdecl gsys_AcquireKeyboard(void);

// gsys_ff.c
int __cdecl gsys_FFAllocEffectSlot(void);
void __fastcall gsys_FFFreeEffectSlot(int id);
u8 __fastcall gsys_FFCreateDefaultEffect(void* device2, void* P32* outEffect);
int __fastcall gsys_FFPlayEffect(u8 joystick, u16* params);
u8 __fastcall gsys_FFStopEffect(int id);
u8 __fastcall gsys_FFIsEffectValid(int id);
void __fastcall gsys_FFStopAll(u32 unused);
void __fastcall gsys_FFReapFinished(u32 unused);
void __fastcall gsys_FFReleaseDefaultEffect(u32 unused, u8* p);
void __cdecl gsys_InitFFEffects(void);
void __cdecl gsys_FFShutdown(void);
u8 __fastcall gsys_FFIsEffectActive(int id);
