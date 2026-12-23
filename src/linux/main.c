// Native Linux build: the program's entry. Finds the game's folder, then goes on like the Windows one (re/standalone.c).
//
//   RE_GAME_DIR   the game's folder: the one with data.hdr, or the one above its data_pc. Default: the current one, else the program's own
//   RE_CD_DIR     the folder with the CD's files. Default: the game's folder
#include "linux.h"

#include <stdlib.h>
#include <unistd.h>

#include "linux/sdl_window.h"

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdLine, int show);

static int HasGame(void)      // and goes there
{
    char p[LINUX_PATH];
    linux_FilePath(p, "data.hdr");
    if (access(p, R_OK) == 0)
        return 1;
    linux_FilePath(p, "data_pc\\data.hdr");
    if (access(p, R_OK) != 0)
        return 0;
    *strrchr(p, '/') = 0;
    return chdir(p) == 0;
}

static int Run(int argc, char** argv)
{
    const char* dir = getenv("RE_GAME_DIR");
    if (dir && chdir(dir) != 0) {
        fprintf(stderr, "RE_GAME_DIR: no folder %s\n", dir);
        return 1;
    }
    if (!HasGame() && !dir) {
        char exe[LINUX_PATH];
        const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
        exe[n > 0 ? n : 0] = 0;
        char* slash = strrchr(exe, '/');
        if (slash) {
            *slash = 0;
            if (chdir(exe) != 0)
                return 1;
        }
    }
    if (!HasGame()) {
        fprintf(stderr, "The game's files (data.hdr, data.bin) are not here. Start this in the game's folder or name it in "
                        "RE_GAME_DIR.\n");
        return 1;
    }
    linux_cdDir = getenv("RE_CD_DIR");

    size_t size = 64;
    for (int i = 1; i < argc; i++)
        size += strlen(argv[i]) + 1;
    char* line = calloc(1, size);
    strcpy(line, "C:\\BFN\\bfn.exe");
    char* args = line + strlen(line) + 1;
    for (int i = 1; i < argc; i++) {
        strcat(args, argv[i]);
        if (i + 1 < argc)
            strcat(args, " ");
    }
    char* whole = malloc(size * 2);
    sprintf(whole, "%s %s", line, args);
    linux_SetCommandLine(whole);

    if (!linux_InitWindows())
        return 1;
    const int code = WinMain((HINSTANCE)0x400000, NULL, args, 1);
    ExitProcess((UINT)code);
}

#ifdef RE_64
static struct { int argc; char** argv; } s_args;
static void* RunThread(void* unused) { (void)unused; ExitProcess((UINT)Run(s_args.argc, s_args.argv)); }
#endif

int main(int argc, char** argv)
{
#ifdef RE_64
    s_args.argc = argc;
    s_args.argv = argv;
    linux_RunMain(RunThread, NULL);   // on a stack within the game's addresses
#endif
    return Run(argc, argv);
}
