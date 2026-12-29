#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"
#include "utils/dbj_exe_dir.h"

#include <dbj_required_compile_time.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

FILE *dbj_log_file(void)
{
    /*
    file is a static FILE * opened once (guarded by tried) and 
    kept open for the whole process lifetime; there's no matching 
    fclose anywhere. It just rides out to process exit, 
    where the OS reclaims the fd (and the fflush after each write,
     means nothing's left unflushed if the process 
     is killed rather than exiting cleanly).
     */
    static FILE *file = nullptr;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        char logPath[DBJ_EXE_PATH_BUFFER_SIZE];
        dbj_exe_relative_path("speculator.log", logPath);
        file = fopen(logPath, dbj_config.reset_log_on_start ? "w" : "a");
        if (file)
        {
            time_t now = time(nullptr);
            char timestamp[32];
            strftime(timestamp, sizeof timestamp, "%Y-%m-%dT%H:%M:%SZ", gmtime(&now));
            fprintf(file, "%s speculator (%s build)\n", timestamp, DBJ_DEBUG_BUILD ? "DEBUG" : "RELEASE");
            fflush(file);
        } else {
            fprintf(stderr, "%s: %s\n", logPath, strerror(errno));
#if DBJ_DEBUG_BUILD
            /* Debug build: fail loudly and immediately rather than
               quietly riding out the rest of the run on the stderr
               fallback -- a release build still has that fallback, so
               it keeps going for a real user. */
            exit(1);
#endif
        }
    }
    return file;
}
