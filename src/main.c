#include "browser/app.h"

/* The one translation unit that instantiates corelib/dbj_log.h's
   shared FILE* -- see that header's own doc comment. */
#define DBJ_LOG_IMPLEMENTATION
#include <dbj_log.h>

int main(int argc, char *argv[static argc + 1])
{
    return app_run(argc, argv);
}
