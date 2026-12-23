#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include <time.h>

FILE *dbj_log_file(void)
{
    static FILE *file = NULL;
    static int tried = 0;
    if (!tried)
    {
        tried = 1;
        file = fopen("speculator.log", dbj_config.reset_log_on_start ? "w" : "a");
        if (file)
        {
            time_t now = time(NULL);
            char timestamp[32];
            strftime(timestamp, sizeof timestamp, "%Y-%m-%dT%H:%M:%SZ", gmtime(&now));
            fprintf(file, "%s speculator\n", timestamp);
            fflush(file);
        }
    }
    return file;
}
