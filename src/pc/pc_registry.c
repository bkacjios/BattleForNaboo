// Values the launcher stores under HKLM\Software\LucasArts Entertainment Company LLC\Battle For Naboo\Retail.
#include "re/hook.h"
#include "pc/pc_registry.h"

#include <windows.h>
#include "sdl/registry.h"   // RE_SDL: bfn_re.ini
#include <string.h>

RE_FUNC(0x00504C03, void*, __cdecl, crt_malloc, (u32 size));
RE_FUNC(0x00504CB5, void, __cdecl, crt_free, (void* p));

enum { REG_BUFFER = 0x400, REG_FAILED = 1, REG_BAD_ARGS = 0xFF };

// Copies up to size - 1 bytes of a value to out. Returns 0, or 1 if the key or value is missing or empty.
// Quirks: the terminator goes into the temporary buffer, so a longer value leaves out unterminated; the type of the value
// is not checked.
u8 __fastcall PcRegistry_ReadValue(void* out, const char* name, u32 size)
{
    u8 result = 0;
    if (out == NULL || name == NULL)
        return REG_BAD_ARGS;

    u8* data = crt_malloc(REG_BUFFER);
    DWORD bytes = REG_BUFFER;
    HKEY P32 software = NULL;
    HKEY P32 company = NULL;
    HKEY P32 game = NULL;
    HKEY P32 retail = NULL;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software", 0, KEY_READ, &software) == 0) {
        if (RegOpenKeyExA(software, "LucasArts Entertainment Company LLC", 0, KEY_READ, &company) == 0) {
            if (RegOpenKeyExA(company, "Battle For Naboo", 0, KEY_READ, &game) == 0) {
                if (RegOpenKeyExA(game, "Retail", 0, KEY_READ, &retail) == 0) {
                    if (RegQueryValueExA(retail, name, NULL, NULL, data, &bytes) == 0 && bytes != 0) {
#ifdef RE_FIXES
                        data[bytes < REG_BUFFER ? bytes : REG_BUFFER - 1] = 0;
                        strncpy(out, (const char*)data, size - 1);
                        ((char*)out)[(s32)(size - 1)] = 0;
#else
                        strncpy(out, (const char*)data, size - 1);
                        data[size - 1] = 0;
#endif
                    } else {
                        result = REG_FAILED;
                    }
                } else {
                    result = REG_FAILED;
                }
                if (retail != NULL)
                    RegCloseKey(retail);
            } else {
                result = REG_FAILED;
            }
            if (game != NULL)
                RegCloseKey(game);
        } else {
            result = REG_FAILED;
        }
        if (company != NULL)
            RegCloseKey(company);
    } else {
        result = REG_FAILED;
    }
    if (software != NULL)
        RegCloseKey(software);
    crt_free(data);
    return result;
}
RE_HOOK(0x004F24A0, PcRegistry_ReadValue);

#ifdef RE_MODERN_RENDERER
// Not in the original: saves a text among the launcher's values.
void PcRegistry_WriteValue(const char* name, const char* text)
{
    HKEY P32 retail = NULL;
    LSTATUS r = RegCreateKeyExA(HKEY_LOCAL_MACHINE, "Software\\LucasArts Entertainment Company LLC\\Battle For Naboo\\Retail", 0,
                                NULL, 0, KEY_WRITE, NULL, &retail, NULL);
    if (r == 0) {
        r = RegSetValueExA(retail, name, 0, REG_SZ, (const BYTE*)text, (DWORD)strlen(text) + 1);
        RegCloseKey(retail);
    }
    if (r != 0)
        re_Log("settings: cannot save %s (error %ld)", name, (long)r);
}
#endif
