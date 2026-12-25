#ifndef DBJ_CONFIG_H
#define DBJ_CONFIG_H

/*
    dbj_config.h -- speculator.ini, read once at startup.

    speculator.ini sits beside the running executable, in bin/ (see
    utils/dbj_exe_dir.h), not the caller's current working directory --
    same for speculator.log, see dbj_browser_log.h. A missing file, a
    missing key, or a value that fails to parse all
    leave dbj_config at the default already set below -- never a
    crash, never a magic/invalid value. The exceptions are
    speculator_arena/speculator_memory (architecture/feasible/allocator_choice.md)
    and load_local_tests: see the field comments below.
*/

typedef struct
{
    /* Nonzero: speculator.log is truncated at startup. Zero: appended
       to, across runs. */
    int reset_log_on_start;
    char copyright[128];
    /* Debug builds only (see DBJ_DEBUG_BUILD) -- ignored otherwise, as
       an unrecognized key would be. 0, the default: nothing auto-opens.
       1..64: beyond the usual blank first tab, opens each of pages/'s
       five rendering-feature test pages (see pages/chapter.html) in
       its own tab, this many times over. Out of range, or unparseable,
       and dbj_config_load logs the error and exits, same as
       speculator_arena/speculator_memory. */
    int load_local_tests;
    /* speculator_arena: present and nonzero selects the ARENA
       allocator, sized to this many MB -- dbj_config_load validates
       it to [5, RAM/2] and exits the process if it is out of range or
       does not parse, since running on a size nobody asked for is
       worse than not running. 0 means the key was absent: then
       speculator_memory decides. See
       architecture/feasible/allocator_choice.md. */
    int speculator_arena_megabytes;
    /* speculator_memory: sizes the TLSF pool in MB, same validation
       and exit-on-error as speculator_arena_megabytes. Ignored when
       speculator_arena_megabytes is set. 0 means absent: the TLSF
       pool then defaults to 5 MB. */
    int speculator_memory_megabytes;
    /* Nonzero: drawStatusBar() draws the one-line bar at the bottom of
       the window. Zero: no status bar, no extra per-frame work. */
    int show_statusbar;
} DbjConfig;

extern DbjConfig dbj_config;

constexpr int semverStrSize = 32;

/* App semver -- set once by main.c's semver_constructor, before main()
   runs. Not read from speculator.ini: a build-time constant, not a
   runtime setting. */
extern char SPECULATOR_SEMVER_STR[semverStrSize];

/* Call once, before anything logs -- the very first statement of
   main(), so every DBJ_LOG/DBJ_ERR_LOG call anywhere in the program,
   including the very first one, sees the real config. */
void dbj_config_load(void);

#endif // DBJ_CONFIG_H
