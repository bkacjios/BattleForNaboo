// RE_SDL: the registry, as the text file bfn_re.ini in the game's folder. A section for each key, with lines
//
//   name = type "text"        the bytes of a string, its final 0 included
//   name = type 01 02 ...     anything else, in hexadecimal
//
// type is the registry's (1 string, 4 number). Keys always exist. The values are the launcher's, and those of
// modern_options.c, which the options menu writes too.
// On Windows the first start, without the file, takes over what the real registry has.
#define RE_REAL_REGISTRY
#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "re/hook.h"
#include "sdl/registry.h"

#define INI "bfn_re.ini"

typedef struct Value { struct Value* P32 next; char * P32 key, * P32 name; DWORD type, size; BYTE* P32 data; } Value;
static Value* P32 s_values;
static SRWLOCK s_lock = SRWLOCK_INIT;

static Value* P32* Find(const char* key, const char* name)
{
    Value* P32* v = &s_values;
    while (*v && (strcasecmp((*v)->key, key) != 0 || strcasecmp((*v)->name, name) != 0))
        v = &(*v)->next;
    return v;
}

static void Put(const char* key, const char* name, DWORD type, const void* data, DWORD size)
{
    Value* P32* at = Find(key, name);
    if (!*at) {
        *at = calloc(1, sizeof **at);
        (*at)->key = strdup(key);
        (*at)->name = strdup(name);
    }
    Value* v = *at;
    BYTE* copy = malloc(size + 1);
    memcpy(copy, data, size);
    free(v->data);
    v->data = copy;
    v->size = size;
    v->type = type;
}

static void Save(void);

static const char s_gameKey[] = "HKEY_LOCAL_MACHINE\\Software\\LucasArts Entertainment Company LLC\\Battle For Naboo\\Retail";

#ifdef _WIN32
static void ImportKey(HKEY root, const char* path, const char* key)   // path: below root; key: the name of the section
{
    HKEY h;
    if (RegOpenKeyExA(root, path, 0, KEY_QUERY_VALUE, &h) != ERROR_SUCCESS)
        return;
    char name[256];
    static BYTE data[4096];
    for (DWORD i = 0;; i++) {
        DWORD nameLen = sizeof name, type, size = sizeof data;
        const LSTATUS r = RegEnumValueA(h, i, name, &nameLen, NULL, &type, data, &size);
        if (r == ERROR_MORE_DATA)
            continue;
        if (r != ERROR_SUCCESS)
            break;
        if (name[0])
            Put(key, name, type, data, size);
    }
    RegCloseKey(h);
}
#endif

static void Load(void)   // s_lock held
{
    static int loaded;
    if (loaded)
        return;
    loaded = 1;
    FILE* f = fopen(INI, "r");
#ifdef _WIN32
    if (!f) {
        ImportKey(HKEY_LOCAL_MACHINE, strchr(s_gameKey, '\\') + 1, s_gameKey);
        Save();
        return;
    }
#endif
    static char line[65536], section[512];
    static BYTE data[32768];
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char* eq;
        if (line[0] == '[' && strrchr(line, ']')) {
            *strrchr(line, ']') = 0;
            snprintf(section, sizeof section, "%s", line + 1);
        } else if ((eq = strstr(line, " = ")) != NULL) {
            *eq = 0;
            char* p = eq + 3;
            const DWORD type = strtoul(p, &p, 10);
            DWORD n = 0;
            while (*p == ' ')
                p++;
            if (*p == '"') {
                char* end = strrchr(p + 1, '"');
                if (end)
                    *end = 0;
                n = (DWORD)snprintf((char*)data, sizeof data, "%s", p + 1) + 1;
            } else {
                for (char* end; n < sizeof data; n++, p = end) {
                    const unsigned long v = strtoul(p, &end, 16);
                    if (end == p)
                        break;
                    data[n] = (BYTE)v;
                }
            }
            Put(section, line, type, data, n);
        }
    }
    if (f)
        fclose(f);
}

static void Save(void)
{
    FILE* f = fopen(INI ".new", "w");
    if (!f) {
        re_Log("settings: cannot write " INI);
        return;
    }
    // values of one key together: for each key, at its first value
    for (Value* a = s_values; a; a = a->next) {
        int first = 1;
        for (Value* b = s_values; b != a; b = b->next)
            first &= strcasecmp(a->key, b->key) != 0;
        for (Value* v = a; first && v; v = v->next) {
            if (strcasecmp(a->key, v->key) != 0)
                continue;
            if (v == a)
                fprintf(f, "%s[%s]\n", ftell(f) ? "\n" : "", a->key);
            fprintf(f, "%s = %lu", v->name, v->type);
            int text = v->size > 1 && v->data[v->size - 1] == 0;
            for (DWORD i = 0; i + 1 < v->size; i++)
                text &= isprint(v->data[i]) != 0;
            if (text)
                fprintf(f, " \"%s\"", (char*)v->data);
            else
                for (DWORD i = 0; i < v->size; i++)
                    fprintf(f, " %02x", v->data[i]);
            fputc('\n', f);
        }
    }
    if (fclose(f) != 0 || !MoveFileExA(INI ".new", INI, MOVEFILE_REPLACE_EXISTING))
        re_Log("settings: cannot write " INI);
}

// A key is its path.
static const char* PathOf(HKEY key)
{
    return key == HKEY_LOCAL_MACHINE ? "HKEY_LOCAL_MACHINE" : key == HKEY_CURRENT_USER ? "HKEY_CURRENT_USER" : (const char*)key;
}

LSTATUS WINAPI plat_RegOpenKeyExA(HKEY parent, const char* name, DWORD options, DWORD access, HKEY P32* out)
{
    (void)options, (void)access;
    const char* p = PathOf(parent);
    char* path = malloc(strlen(p) + strlen(name) + 2);
    sprintf(path, "%s\\%s", p, name);
    *out = (HKEY)path;
    return ERROR_SUCCESS;
}

LSTATUS WINAPI plat_RegCloseKey(HKEY key)
{
    free(key);
    return ERROR_SUCCESS;
}

LSTATUS WINAPI plat_RegQueryValueExA(HKEY key, const char* name, DWORD* reserved, DWORD* type, BYTE* data, DWORD* size)
{
    (void)reserved;
    LSTATUS r = ERROR_FILE_NOT_FOUND;
    AcquireSRWLockExclusive(&s_lock);
    Load();
    const Value* v = *Find(PathOf(key), name);
    if (v) {
        if (type)
            *type = v->type;
        r = data && *size < v->size ? 234 /* ERROR_MORE_DATA */ : ERROR_SUCCESS;
        if (data && r == ERROR_SUCCESS)
            memcpy(data, v->data, v->size);
        if (size)
            *size = v->size;
    }
    ReleaseSRWLockExclusive(&s_lock);
    return r;
}

LSTATUS WINAPI plat_RegCreateKeyExA(HKEY parent, const char* name, DWORD reserved, char* cls, DWORD options, DWORD access,
                                    const SECURITY_ATTRIBUTES* security, HKEY P32* out, DWORD* disposition)
{
    (void)reserved, (void)cls, (void)security, (void)disposition;
    return plat_RegOpenKeyExA(parent, name, options, access, out);
}

LSTATUS WINAPI plat_RegSetValueExA(HKEY key, const char* name, DWORD reserved, DWORD type, const BYTE* data, DWORD size)
{
    (void)reserved;
    AcquireSRWLockExclusive(&s_lock);
    Load();
    const Value* v = *Find(PathOf(key), name);
    if (!v || v->type != type || v->size != size || memcmp(v->data, data, size) != 0) {
        Put(PathOf(key), name, type, data, size);
        Save();
    }
    ReleaseSRWLockExclusive(&s_lock);
    return ERROR_SUCCESS;
}
