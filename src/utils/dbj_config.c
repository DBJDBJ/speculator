#include "utils/dbj_config.h"
#include "utils/dbj_browser_log.h"

#define DBJ_INIFILE_IMPLEMENTATION
#include <third_party/inifile/inifile.h>

#include <dbj_alloc.h>
#include <dbj_required_compile_time.h>
#include <utils/dbj_exe_dir.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

dbj_config_t dbj_config = {
    .reset_log_on_start = true,
    .load_local_tests = 0,
    .home_url = "",
    .search_url = "https://duckduckgo.com/html/?q=%s",
    .speculator_arena_megabytes = 0,
    .speculator_memory_megabytes = 0,
    .cache_folders_max_size_megabytes = 256,
    .show_statusbar = false,
    .script_content_parsing = false,
    .render_images = false,
    .render_fonts = false,
};

/* Shared by speculator_arena/speculator_memory/cache_folders_max_size/load_local_tests: an
   out-of-range or unparseable value is logged and the process exits,
   the one family of keys dbj_config does not quietly default. */
static int dbj_config_int_or_exit(const char *key, const char *value, long min, long max, const char *unit)
{
    char *end = nullptr;
    long parsed = strtol(value, &end, 10);

    if (value[0] == '\0' || *end != '\0' || parsed < min || parsed > max)
    {
        // architecture/feasible/application/allocator_choice.md's "Decision and reason" requires
        // this stderr line and the exit unconditionally, release builds included;
        // DBJ_FATAL_LOG only adds its own stderr print and exit in debug builds,
        // so both are repeated here explicitly for the release case.
        fprintf(stderr, "speculator.ini: %s = %s is invalid, must be %ld..%ld%s\n", key, value, min, max, unit);
        DBJ_FATAL_LOG("speculator.ini: %s = %s is invalid, must be %ld..%ld%s", key, value, min, max, unit);
        exit(1);
    }
    return (int)parsed;
}

/* speculator_arena/speculator_memory, architecture/feasible/application/allocator_choice.md:
   min 5 MB, max RAM/2. */
static int dbj_config_megabytes_or_exit(const char *key, const char *value)
{
    long maxMegabytes = (long)(dbj_alloc_available_ram_bytes() / (1024 * 1024) / 2);
    return dbj_config_int_or_exit(key, value, 5, maxMegabytes, " MB");
}

/* "true"/quoted-or-bare values, same quote-stripping convention as
   corelib_smoke_test.c's own ini_semver_handler. */
static int dbj_config_handler(void *user, const char section[static MAX_SECTION],
                               const char name[static MAX_NAME],
                               const char value[static DBJ_INIFILE_MAX_LINE])
{
    (void)user;

    char unquoted[DBJ_INIFILE_MAX_LINE];
    size_t len = strlen(value);
    if (len >= 2 && value[0] == '"' && value[len - 1] == '"')
        snprintf(unquoted, sizeof unquoted, "%.*s", (int)(len - 2), value + 1);
    else
        snprintf(unquoted, sizeof unquoted, "%s", value);

    if (strcmp(name, "reset_log_on_start") == 0)
        dbj_config.reset_log_on_start = (strcmp(unquoted, "true") == 0);
#if DBJ_DEBUG_BUILD
    else if (strcmp(name, "load_local_tests") == 0)
    {
        if (strcmp(section, "DEBUG") == 0)
            dbj_config.load_local_tests = dbj_config_int_or_exit(name, unquoted, 1, 64, "");
        else
            DBJ_WARN_LOG("speculator.ini: load_local_tests belongs under [DEBUG], ignoring the one in section \"%s\"", section);
    }
#endif
    else if (strcmp(name, "speculator_home") == 0)
        snprintf(dbj_config.home_url, sizeof dbj_config.home_url, "%.*s", (int)sizeof dbj_config.home_url - 1, unquoted);
    else if (strcmp(name, "speculator_search") == 0)
        snprintf(dbj_config.search_url, sizeof dbj_config.search_url, "%.*s", (int)sizeof dbj_config.search_url - 1, unquoted);
    else if (strcmp(name, "speculator_arena") == 0)
        dbj_config.speculator_arena_megabytes = dbj_config_megabytes_or_exit(name, unquoted);
    else if (strcmp(name, "speculator_memory") == 0)
        dbj_config.speculator_memory_megabytes = dbj_config_megabytes_or_exit(name, unquoted);
    else if (strcmp(name, "cache_folders_max_size") == 0)
        dbj_config.cache_folders_max_size_megabytes = dbj_config_int_or_exit(name, unquoted, 0, 1024 * 1024, " MB");
    else if (strcmp(name, "speculator_statusbar") == 0)
        dbj_config.show_statusbar = (strcmp(unquoted, "true") == 0);
    else if (strcmp(name, "script_content_parsing") == 0)
        dbj_config.script_content_parsing = (strcmp(unquoted, "true") == 0);
    else if (strcmp(name, "render_images") == 0)
        dbj_config.render_images = (strcmp(unquoted, "true") == 0);
    else if (strcmp(name, "render_fonts") == 0)
        dbj_config.render_fonts = (strcmp(unquoted, "true") == 0);

    return 1;
}

void dbj_config_load(void)
{
    char iniPath[DBJ_EXE_PATH_BUFFER_SIZE];
    dbj_exe_relative_path("speculator.ini", iniPath);

    Inifile_result result = ini_parse(iniPath, dbj_config_handler, nullptr);
    if (result.error_)
        DBJ_WARN_LOG("could not open %s (errno %d), using defaults", iniPath, result.error_);
    else if (result.optional_line_no_)
        DBJ_WARN_LOG("parse error at line %d in %s", result.optional_line_no_, iniPath);
}
