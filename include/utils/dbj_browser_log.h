#ifndef DBJ_BROWSER_LOG_H
#define DBJ_BROWSER_LOG_H

/*
    dbj_browser_log.h -- file-backed logging for the GUI app.

    Speculator is a GUI app with no reliable attached console: launched
    from a desktop entry, stdout/stderr may go nowhere, and relying on
    shell redirection (`./speculator > log.txt 2>&1`) only helps when
    it happens to be launched from a shell in the first place. So
    instead of corelib's DBJ_SIMPLE_LOG/DBJ_SIMPLE_ERR_LOG (stdout and
    stderr, meant for the CLI smoke test's console), DBJ_LOG/DBJ_ERR_LOG
    here write to a log file the app opens itself, deterministically,
    regardless of how it was launched.

        DBJ_LOG(fmt, ...)      -- an informational line
        DBJ_ERR_LOG(fmt, ...)  -- an error line, same file, same format

    The log file is speculator.log in the process's current working
    directory (make run launches from the repo root, so that is where
    it lands); dbj_config.h's reset_log_on_start says whether it is
    truncated or appended to at the first write of a run. Either way
    it is kept open and flushed after every line so a crash does not
    lose what led up to it. If it cannot be opened (read-only cwd,
    etc.), both macros fall back to stderr rather than silently
    dropping the line.

    dbj_log_file() has external linkage and exactly one definition
    (src/utils/dbj_browser_log.c): were it `static` here, as a plain
    header-only function, every .c file that includes this header
    would get its own independent copy -- and its own independent
    fopen("speculator.log", ...), each one truncating what the last
    one wrote, the moment a second file called DBJ_LOG.
*/
#include <stdio.h>

FILE *dbj_log_file(void);

#define DBJ_LOG(fmt, ...)                                                    \
    do {                                                                     \
        FILE *dbj_log_target_ = dbj_log_file() ? dbj_log_file() : stderr;    \
        fprintf(dbj_log_target_, "[LOG][%s:%d] " fmt "\n",                        \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);              \
        fflush(dbj_log_target_);                                            \
    } while (0)

#define DBJ_ERR_LOG(fmt, ...)                                                \
    do {                                                                     \
        FILE *dbj_log_target_ = dbj_log_file() ? dbj_log_file() : stderr;    \
        fprintf(dbj_log_target_, "[ERR][%s:%d] " fmt "\n",               \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);              \
        fflush(dbj_log_target_);                                            \
    } while (0)

#endif // DBJ_BROWSER_LOG_H
