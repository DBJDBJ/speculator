#include "utils/dbj_config.h"
#include <dbj_log.h>

#define DBJ_INIFILE_IMPLEMENTATION
#include <third_party/inifile/inifile.h>

#include <dbj_alloc.h>
#include <dbj_defer.h>
#include <dbj_required_compile_time.h>
#include <dbj_exe_dir.h>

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

/* Written once, the first time speculator.ini is missing, so there is
   something beside the executable to edit instead of a silent,
   unexplained default. Every key commented out at the same neutral
   default dbj_config's own initializer above already holds, except
   reset_log_on_start, which that initializer already sets true. */
static void write_default_ini(const char *path)
{
    FILE *file = fopen(path, "w");
    if (!file)
    {
        DBJ_WARN_LOG("could not create default %s, using defaults", path);
        return;
    }
    defer { fclose(file); }

    fputs(
        "reset_log_on_start = true\n"
        "# speculator_statusbar = true\n"
        "\n"
        "# off by default: a <script> element's content is skipped outright\n"
        "# on: that content is tokenized as a DOM text node -- still hidden from\n"
        "# layout, still never executed\n"
        "# script_content_parsing = true\n"
        "\n"
        "# off by default: an <img> always shows the generic 300x150 placeholder box,\n"
        "# and nothing is ever painted into an img's or an inline svg's box\n"
        "# on: an img's \"src\" is fetched, and an inline svg's own markup rasterized,\n"
        "# both to size the box to the real content and to actually paint it in --\n"
        "# canvas stays a placeholder either way, it has no \"src\" or markup to decode\n"
        "# render_images = true\n"
        "\n"
        "# off by default: @font-face is still parsed (cheap, no network) but never fetched --\n"
        "# font-family falls through to a system or bundled font exactly as if the page had no\n"
        "# @font-face at all\n"
        "# on: the first loadable src in each @font-face rule is fetched and decoded, and\n"
        "# font-family can match it by name\n"
        "# render_fonts = true\n"
        "\n"
        "# if not here home page will be \"blank\" and tab title will be \"Home\"\n"
        "# otherwise this value and tab title will be page title\n"
        "# speculator_home = \"https://politika.rs\"\n"
        "\n"
        "# address bar text that does not look like a URL is sent here instead, %s replaced with\n"
        "# the typed text, percent-encoded. Default (used if this key is absent) is DuckDuckGo's\n"
        "# no-JavaScript results page, since Speculator renders no JavaScript.\n"
        "# speculator_search = \"https://duckduckgo.com/html/?q=%s\"\n"
        "\n"
        "# either key, if present, must be 5..RAM/2 MB or speculator exits with an error\n"
        "# use an ARENA of this size instead of TLSF\n"
        "# speculator_arena = 15\n"
        "# size the TLSF pool instead of the default; ignored if speculator_arena is present\n"
        "# speculator_memory = 64\n"
        "\n"
        "# copies of what was downloaded are kept on disk, so it is not downloaded again without need\n"
        "# size limit in MB, 256 if this key is absent; 0 keeps nothing\n"
        "# cache_folders_max_size = 256\n"
        "\n"
        "[DEBUG]\n"
        "# only in debug build\n"
        "# this opens each of pages/'s rendering-feature test pages in a separate tab\n"
        "# value is how many times to repeat that\n"
        "# min value is 1, max value is 64\n"
        "# on invalid value log the error, printf the error to stderr and exit\n"
        "# load_local_tests = 2\n",
        file);
}

void dbj_config_load(void)
{
    char iniPath[DBJ_EXE_PATH_BUFFER_SIZE];
    dbj_exe_relative_path("speculator.ini", iniPath);

    Inifile_result result = ini_parse(iniPath, dbj_config_handler, nullptr);
    if (result.error_)
    {
        write_default_ini(iniPath);
        result = ini_parse(iniPath, dbj_config_handler, nullptr);
    }
    if (result.error_)
        DBJ_WARN_LOG("could not open %s (errno %d), using defaults", iniPath, result.error_);
    else if (result.optional_line_no_)
        DBJ_WARN_LOG("parse error at line %d in %s", result.optional_line_no_, iniPath);
}
