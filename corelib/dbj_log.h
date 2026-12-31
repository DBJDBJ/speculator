#pragma once
/*
    dbj_log.h -- STB-style single-header, file-backed logging.

    Every translation unit that logs just includes this header. Exactly
    one translation unit -- the one owning main() -- instead writes

        #define DBJ_LOG_IMPLEMENTATION
        #include <dbj_log.h>

    before any other include of this header: the same one-definition
    convention every stb_*.h header uses, needed here because
    dbj_log_file() must open exactly one shared FILE*, not one per
    translation unit -- were dbj_log_file() `static`, as a plain
    header-only function, every .c file that includes this header
    would get its own independent copy, and its own independent
    fopen(), each one truncating what the last one wrote the moment a
    second file calls DBJ_LOG.

        DBJ_LOG(fmt, ...)       -- an informational line
        DBJ_WARN_LOG(fmt, ...)  -- a warning line, same file, same format
        DBJ_ERR_LOG(fmt, ...)   -- an error line, same file, same format
        DBJ_FATAL_LOG(fmt, ...) -- an error line; in debug builds it also
                                   prints to stderr and exits (exit(1)).
                                   In release builds it only logs: a
                                   caller that must terminate regardless
                                   of build calls exit() itself right
                                   after it.

    Where the lines go: dbj_log_init(path, truncate), called at most
    once, before the first log line of the run, opens path (truncating
    it first if truncate is true, appending otherwise) and keeps it
    open, flushed after every line so a crash does not lose what led up
    to it, for the rest of the process. Callers decide where that is
    and whether to reset it -- a GUI app with no reliable console might
    resolve path next to its own executable and read the truncate/
    append choice from its own config; a console tool might not call
    dbj_log_init() at all. Never called, or the path can't be opened:
    DBJ_LOG/DBJ_WARN_LOG fall back to stdout, DBJ_ERR_LOG/DBJ_FATAL_LOG
    to stderr, rather than silently dropping the line.
*/
#include <stdio.h>
#include <stdlib.h>
#include <dbj_required_compile_time.h>

void dbj_log_init(const char *path, bool truncate);
[[nodiscard]] FILE *dbj_log_file(void);

#define DBJ_LOG(fmt, ...)                                                   \
    do {                                                                    \
        FILE *dbj_log_target_ = dbj_log_file() ? dbj_log_file() : stdout;   \
        fprintf(dbj_log_target_, "[LOG][%s:%d] " fmt "\n",                  \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);             \
        fflush(dbj_log_target_);                                           \
    } while (0)

#define DBJ_WARN_LOG(fmt, ...)                                              \
    do {                                                                    \
        FILE *dbj_log_target_ = dbj_log_file() ? dbj_log_file() : stdout;   \
        fprintf(dbj_log_target_, "[WARN][%s:%d] " fmt "\n",                 \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);             \
        fflush(dbj_log_target_);                                           \
    } while (0)

#define DBJ_ERR_LOG(fmt, ...)                                               \
    do {                                                                    \
        FILE *dbj_log_target_ = dbj_log_file() ? dbj_log_file() : stderr;   \
        fprintf(dbj_log_target_, "[ERR][%s:%d] " fmt "\n",                  \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);             \
        fflush(dbj_log_target_);                                           \
    } while (0)

#if DBJ_DEBUG_BUILD
#define DBJ_FATAL_LOG(fmt, ...)                                             \
    do {                                                                    \
        FILE *dbj_log_target_ = dbj_log_file() ? dbj_log_file() : stderr;   \
        fprintf(dbj_log_target_, "[FATAL][%s:%d] " fmt "\n",                \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);             \
        fflush(dbj_log_target_);                                           \
        fprintf(stderr, "[FATAL][%s:%d] " fmt "\n",                        \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);            \
        exit(1);                                                           \
    } while (0)
#else
#define DBJ_FATAL_LOG(fmt, ...)                                             \
    do {                                                                    \
        FILE *dbj_log_target_ = dbj_log_file() ? dbj_log_file() : stderr;   \
        fprintf(dbj_log_target_, "[FATAL][%s:%d] " fmt "\n",                \
                __FILE__, __LINE__ __VA_OPT__(, ) __VA_ARGS__);             \
        fflush(dbj_log_target_);                                           \
    } while (0)
#endif

#ifdef DBJ_LOG_IMPLEMENTATION

#include <errno.h>
#include <string.h>
#include <time.h>

static char dbj_log_path_[4096];
static bool dbj_log_truncate_;

void dbj_log_init(const char *path, bool truncate)
{
    snprintf(dbj_log_path_, sizeof dbj_log_path_, "%s", path);
    dbj_log_truncate_ = truncate;
}

FILE *dbj_log_file(void)
{
    /* file is a static FILE * opened once (guarded by tried) and kept
       open for the whole process lifetime; there's no matching
       fclose anywhere. It just rides out to process exit, where the
       OS reclaims the fd (and the fflush after each write means
       nothing's left unflushed if the process is killed rather than
       exiting cleanly). */
    static FILE *file = nullptr;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        if (dbj_log_path_[0])
        {
            file = fopen(dbj_log_path_, dbj_log_truncate_ ? "w" : "a");
            if (file)
            {
                time_t now = time(nullptr);
                char timestamp[32];
                strftime(timestamp, sizeof timestamp, "%Y-%m-%dT%H:%M:%SZ", gmtime(&now));
                fprintf(file, "%s log opened (%s build)\n", timestamp, DBJ_DEBUG_BUILD ? "DEBUG" : "RELEASE");
                fflush(file);
            }
            else
            {
                fprintf(stderr, "%s: %s\n", dbj_log_path_, strerror(errno));
#if DBJ_DEBUG_BUILD
                /* Debug build: fail loudly and immediately rather than
                   quietly riding out the rest of the run on the
                   stderr fallback -- a release build still has that
                   fallback, so it keeps going for a real user. */
                exit(1);
#endif
            }
        }
    }
    return file;
}

#endif // DBJ_LOG_IMPLEMENTATION
