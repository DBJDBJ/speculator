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
#include <direct.h>
#else
#include <unistd.h>
#endif

enum { DBJ_EXE_PATH_BUFFER_SIZE = 4096 };

/* Writes the directory the running executable lives in, no trailing
   separator; empty string if it can't be resolved. */
static inline void dbj_exe_dir(char out[static DBJ_EXE_PATH_BUFFER_SIZE])
{
#if defined(_WIN32)
    DWORD length = GetModuleFileNameA(nullptr, out, DBJ_EXE_PATH_BUFFER_SIZE);
    out[length < DBJ_EXE_PATH_BUFFER_SIZE ? length : DBJ_EXE_PATH_BUFFER_SIZE - 1] = '\0';
#else
    ssize_t length = readlink("/proc/self/exe", out, DBJ_EXE_PATH_BUFFER_SIZE - 1);
    out[length > 0 ? length : 0] = '\0';
#endif

    char *lastSeparator = strrchr(out, '/');
#if defined(_WIN32)
    char *lastBackslash = strrchr(out, '\\');
    if (lastBackslash > lastSeparator)
        lastSeparator = lastBackslash;
#endif
    if (lastSeparator)
        *lastSeparator = '\0';
    else
        out[0] = '\0';
}

/* Writes "<dir of the running executable>/filename" into out. If the
   executable's own path can't be resolved, out holds just filename,
   so callers still get something usable relative to the process's
   cwd rather than a crash. */
static inline void dbj_exe_relative_path(const char *filename,
                                          char out[static DBJ_EXE_PATH_BUFFER_SIZE])
{
    char dir[DBJ_EXE_PATH_BUFFER_SIZE];
    dbj_exe_dir(dir);
    snprintf(out, DBJ_EXE_PATH_BUFFER_SIZE, "%s%s%s", dir, dir[0] ? "/" : "", filename);
}

/* Makes the project root -- the running executable's parent directory,
   bin/.. -- the process's cwd. assets/ and pages/ are opened all over
   src/ with plain paths relative to the repo root, by long-standing
   convention; that only resolves by accident when the caller's cwd
   happens to already be the repo root. Call once, first thing in
   main(), so it holds regardless of how/where the binary was
   launched from. A no-op, silently, if either directory can't be
   resolved -- same "never a crash over a path" spirit as
   dbj_config.h. */
static inline void dbj_chdir_project_root(void)
{
    char dir[DBJ_EXE_PATH_BUFFER_SIZE];
    dbj_exe_dir(dir);
    if (dir[0] == '\0')
        return;

    char *lastSeparator = strrchr(dir, '/');
#if defined(_WIN32)
    char *lastBackslash = strrchr(dir, '\\');
    if (lastBackslash > lastSeparator)
        lastSeparator = lastBackslash;
#endif
    if (!lastSeparator)
        return;
    *lastSeparator = '\0';

    // A bare (void)chdir(...) still warns under _FORTIFY_SOURCE
    // (-O2 release builds): chdir is warn_unused_result there, and
    // only an actual use of the result silences it.
#if defined(_WIN32)
    int chdirFailed = _chdir(dir);
#else
    int chdirFailed = chdir(dir);
#endif
    if (chdirFailed)
        fprintf(stderr, "dbj_chdir_project_root: could not chdir to %s\n", dir);
}

#endif // DBJ_EXE_DIR_H
