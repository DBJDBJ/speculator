#ifndef DBJ_CONFIG_H
#define DBJ_CONFIG_H

/*
    dbj_config.h -- speculator.ini, read once at startup.

    speculator.ini sits in the process's current working directory
    (make run launches from the repo root, so that is where it lands --
    same assumption dbj_browser_log.h makes about speculator.log). A
    missing file, a missing key, or a value that fails to parse all
    leave dbj_config at the default already set below -- never a
    crash, never a magic/invalid value. The one exception is
    speculator_arena/speculator_memory: see the field comments below
    and architecture/feasible/allocator_choice.md.
*/

typedef struct
{
    /* Nonzero: speculator.log is truncated at startup. Zero: appended
       to, across runs. */
    int reset_log_on_start;
    char copyright[128];
    /* Nonzero: the first tab opens on pages/chapter.html, the local
       test-pages list, instead of a blank New Tab. */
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
