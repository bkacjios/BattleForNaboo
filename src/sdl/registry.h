// RE_SDL: the registry functions that the game uses, over bfn_re.ini (registry.c). Include it after windows.h.
// The names must differ from those of Windows, which the same program links.
#pragma once
#ifdef RE_SDL
LSTATUS WINAPI plat_RegOpenKeyExA(HKEY parent, const char* name, DWORD options, DWORD access, HKEY* out);
LSTATUS WINAPI plat_RegQueryValueExA(HKEY key, const char* name, DWORD* reserved, DWORD* type, BYTE* data, DWORD* size);
LSTATUS WINAPI plat_RegCloseKey(HKEY key);
#ifndef RE_REAL_REGISTRY
#define RegOpenKeyExA plat_RegOpenKeyExA
#define RegQueryValueExA plat_RegQueryValueExA
#define RegCloseKey plat_RegCloseKey
#endif
#endif
