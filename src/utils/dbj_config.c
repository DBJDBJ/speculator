#include "utils/dbj_config.h"
#include "utils/dbj_browser_log.h"

#define DBJ_INIFILE_IMPLEMENTATION
#include <third_party/inifile/inifile.h>

#include <dbj_alloc.h>
#include <utils/dbj_exe_dir.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

DbjConfig dbj_config = {
    .reset_log_on_start = 1,
    .copyright = "",
    .load_local_tests = 0,
    .speculator_arena_megabytes = 0,
    .speculator_memory_megabytes = 0,
    .show_statusbar = 0,
};

/* speculator_arena/speculator_memory, architecture/feasible/allocator_choice.md:
   min 5 MB, max RAM/2, invalid value logged and the process exits --
   this is the one key pair dbj_config does not quietly default. */
static int dbj_config_megabytes_or_exit(const char *key, const char *value)
{
    char *end = nullptr;
    long megabytes = strtol(value, &end, 10);
    size_t maxMegabytes = dbj_alloc_available_ram_bytes() / (1024 * 1024) / 2;

    if (value[0] == '\0' || *end != '\0' || megabytes < 5 || (size_t)megabytes > maxMegabytes)
    {
        fprintf(stderr, "speculator.ini: %s = %s is invalid, must be 5..%zu MB\n", key, value, maxMegabytes);
        DBJ_ERR_LOG("speculator.ini: %s = %s is invalid, must be 5..%zu MB", key, value, maxMegabytes);
        exit(1);
    }
    return (int)megabytes;
}

/* "true"/quoted-or-bare values, same quote-stripping convention as
   corelib_smoke_test.c's own ini_semver_handler. */
static int dbj_config_handler(void *user, const char section[static MAX_SECTION],
                               const char name[static MAX_NAME],
                               const char value[static DBJ_INIFILE_MAX_LINE])
{
    (void)user;
    (void)section;

    char unquoted[DBJ_INIFILE_MAX_LINE];
    size_t len = strlen(value);
    if (len >= 2 && value[0] == '"' && value[len - 1] == '"')
        snprintf(unquoted, sizeof unquoted, "%.*s", (int)(len - 2), value + 1);
    else
        snprintf(unquoted, sizeof unquoted, "%s", value);

    if (strcmp(name, "reset_log_on_start") == 0)
        dbj_config.reset_log_on_start = (strcmp(unquoted, "true") == 0);
    else if (strcmp(name, "load_local_tests") == 0)
        dbj_config.load_local_tests = (strcmp(unquoted, "true") == 0);
    else if (strcmp(name, "speculator_copyright") == 0)
        snprintf(dbj_config.copyright, sizeof dbj_config.copyright, "%.*s", (int)sizeof dbj_config.copyright - 1, unquoted);
    else if (strcmp(name, "speculator_arena") == 0)
        dbj_config.speculator_arena_megabytes = dbj_config_megabytes_or_exit(name, unquoted);
    else if (strcmp(name, "speculator_memory") == 0)
        dbj_config.speculator_memory_megabytes = dbj_config_megabytes_or_exit(name, unquoted);
    else if (strcmp(name, "speculator_statusbar") == 0)
        dbj_config.show_statusbar = (strcmp(unquoted, "true") == 0);

    return 1;
}

void dbj_config_load(void)
{
    char iniPath[DBJ_EXE_PATH_BUFFER_SIZE];
    dbj_exe_relative_path("speculator.ini", iniPath);

    Inifile_result result = ini_parse(iniPath, dbj_config_handler, nullptr);
    if (result.error_)
        DBJ_ERR_LOG("could not open %s (errno %d), using defaults", iniPath, result.error_);
    else if (result.optional_line_no_)
        DBJ_ERR_LOG("parse error at line %d in %s", result.optional_line_no_, iniPath);
}
