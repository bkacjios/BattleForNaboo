// GUIDs, for the native Linux build (crt.c).
#pragma once
#include <windows.h>
typedef struct GUID { uint32_t Data1; uint16_t Data2, Data3; uint8_t Data4[8]; } GUID;
typedef uint16_t OLECHAR;
int WINAPI StringFromGUID2(const void* guid, uint16_t* out, int size);
