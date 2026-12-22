// Device enumeration, for the start-up code in gsys.
// ghidra: 24
#pragma once
#include "gsys/gsys.h"

s32 __fastcall d3d_EnumerateDevices(VideoDeviceList* list);
