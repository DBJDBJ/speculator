#ifndef DBJ_EXE_DIR_H
#define DBJ_EXE_DIR_H

/*
    dbj_exe_dir.h -- "next to the running executable", not the
    caller's current working directory. speculator.ini and
    speculator.log live beside the binary in bin/; resolving them
    against argv[0]/cwd breaks the moment the binary is launched from
    anywhere else (a desktop entry, a different shell cwd, ...).

    Same technique corelib/corelib_smoke_test.c's own executable_dir()
    uses for corelib_smoke_test.ini.
*/
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

enum { DBJ_EXE_PATH_BUFFER_SIZE = 4096 };

/* Writes "<dir of the running executable>/filename" into out. If the
   executable's own path can't be resolved, out holds just filename,
   so callers still get something usable relative to the process's
   cwd rather than a crash. */
static inline void dbj_exe_relative_path(const char *filename,
                                          char out[static DBJ_EXE_PATH_BUFFER_SIZE])
{
    char exe[DBJ_EXE_PATH_BUFFER_SIZE] = {};

#if defined(_WIN32)
    DWORD length = GetModuleFileNameA(nullptr, exe, sizeof exe);
    exe[length < sizeof exe ? length : sizeof exe - 1] = '\0';
#else
    ssize_t length = readlink("/proc/self/exe", exe, sizeof exe - 1);
    exe[length > 0 ? length : 0] = '\0';
#endif

    char *lastSeparator = strrchr(exe, '/');
#if defined(_WIN32)
    char *lastBackslash = strrchr(exe, '\\');
    if (lastBackslash > lastSeparator)
        lastSeparator = lastBackslash;
#endif
    if (lastSeparator)
        *lastSeparator = '\0';
    else
        exe[0] = '\0';

    snprintf(out, DBJ_EXE_PATH_BUFFER_SIZE, "%s%s%s", exe, exe[0] ? "/" : "", filename);
}

#endif // DBJ_EXE_DIR_H
