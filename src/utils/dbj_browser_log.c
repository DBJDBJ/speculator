#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

FILE *dbj_log_file(void)
{
    static FILE *file = NULL;
    static int tried = 0;
    if (!tried)
    {
        tried = 1;
        file = fopen("speculator.log", dbj_config.reset_log_on_start ? "w" : "a");
    }
    return file;
}
