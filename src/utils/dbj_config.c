#include "utils/dbj_config.h"
#include "utils/dbj_browser_log.h"

#define DBJ_INIFILE_IMPLEMENTATION
#include <third_party/inifile/inifile.h>

#include <stdio.h>
#include <string.h>

DbjConfig dbj_config = {
    .reset_log_on_start = 1,
    .semver = "0.0.0",
    .copyright = "",
    .load_local_tests = 0,
};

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
    else if (strcmp(name, "speculator_semver") == 0)
        snprintf(dbj_config.semver, sizeof dbj_config.semver, "%.*s", (int)sizeof dbj_config.semver - 1, unquoted);
    else if (strcmp(name, "speculator_copyright") == 0)
        snprintf(dbj_config.copyright, sizeof dbj_config.copyright, "%.*s", (int)sizeof dbj_config.copyright - 1, unquoted);

    return 1;
}

void dbj_config_load(void)
{
    Inifile_result result = ini_parse("speculator.ini", dbj_config_handler, NULL);
    if (result.error_)
        DBJ_ERR_LOG("could not open speculator.ini (errno %d), using defaults", result.error_);
    else if (result.optional_line_no_)
        DBJ_ERR_LOG("parse error at line %d in speculator.ini", result.optional_line_no_);
}
