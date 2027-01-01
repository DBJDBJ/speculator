#pragma once

#include <dbj_required_compile_time.h>

/*
    dbj_config.h -- speculator.ini, read once at startup.

    speculator.ini sits beside the running executable, in bin/ (see
    corelib/dbj_exe_dir.h), not the caller's current working directory --
    same for speculator.log, see corelib/dbj_log.h. A missing file, a
    missing key, or a value that fails to parse all
    leave dbj_config at the default already set below -- never a
    crash, never a magic/invalid value. The exceptions are
    speculator_arena/speculator_memory (architecture/feasible/application/allocator_choice.md),
    cache_folders_max_size and load_local_tests: see the field comments below.
*/

typedef struct
{
    /* Nonzero: speculator.log is truncated at startup. Zero: appended
       to, across runs. */
    bool reset_log_on_start;
    /* Debug builds only (see DBJ_DEBUG_BUILD) -- ignored otherwise, as
       an unrecognized key would be. Must sit under speculator.ini's
       [DEBUG] section; one outside it is logged as ignored and left
       at the default. 0, the default: nothing auto-opens. 1..64:
       beyond the usual blank first tab, opens each of pages/'s five
       rendering-feature test pages (see pages/chapter.html) in its
       own tab, this many times over. Out of range, or unparseable,
       and dbj_config_load logs the error and exits, same as
       speculator_arena/speculator_memory. */
    int load_local_tests;
    /* speculator_home: a URL for the browser's very first tab to open
       on startup. Empty, the default: that tab opens blank, titled
       "Home". Set: that tab navigates to the URL immediately (visible
       in the address bar before the page finishes loading), and its
       title becomes the loaded page's own title, same as any other
       tab once a page replaces its titleSurface. */
    char home_url[512];
    /* speculator_search: a %s-templated URL used to build a search request out of address
       bar text that does not look like a URL -- see
       architecture/feasible/application/search_from_address_bar/search_from_address_bar.md.
       Defaults to DuckDuckGo's own no-JavaScript results page, since Speculator runs no
       JavaScript and a typical search homepage would render blank here. %s is replaced
       with the typed text, percent-encoded by resolve_address_bar_input()
       (src/browser/address_resolve.c) -- never left as literal text in the request. */
    char search_url[512];
    /* speculator_arena: present and nonzero selects the ARENA
       allocator, sized to this many MB -- dbj_config_load validates
       it to [5, RAM/2] and exits the process if it is out of range or
       does not parse, since running on a size nobody asked for is
       worse than not running. 0 means the key was absent: then
       speculator_memory decides. See
       architecture/feasible/application/allocator_choice.md. */
    int speculator_arena_megabytes;
    /* speculator_memory: sizes the TLSF pool in MB, same validation
       and exit-on-error as speculator_arena_megabytes. Ignored when
       speculator_arena_megabytes is set. 0 means absent: the TLSF
       pool then defaults to 5 MB. */
    int speculator_memory_megabytes;
    /* cache_folders_max_size: the size limit, in MB, of the copies kept of what was
       downloaded. 256 when absent; 0 switches the cache off. Out of range, or
       unparseable, and dbj_config_load logs the error and exits. See
       architecture/feasible/application/cache_storage/cache_storage.md. */
    int cache_folders_max_size_megabytes;
    /* Nonzero, the default: draw_status_bar() draws the one-line bar at
       the bottom of the window. Zero: no status bar, no extra per-frame
       work. */
    bool show_statusbar;
    /* script_content_parsing: zero (the default) -- the tokenizer
       skips a <script> element's content outright, as if it were not
       there. Nonzero: that content is tokenized like any other text,
       so it exists as a DOM text node -- still hidden from layout by
       style.c's display:none default for <script>, and never
       executed either way. */
    bool script_content_parsing;
    /* render_images: zero (the default) -- an <img>'s box always uses
       the generic replaced-element placeholder size, and no box
       (<img>'s or an inline <svg>'s) ever has real content painted
       into it. Nonzero: an <img>'s "src" is fetched and decoded, and
       an inline <svg>'s own markup is rasterized, both for their real
       pixel size (so the placeholder box is sized to that instead)
       and to actually paint that decoded content into the box. canvas
       stays a placeholder either way -- it has no "src" and no markup
       of its own to decode, only a scripting API nothing here
       executes. */
    bool render_images;
    /* render_fonts: zero (the default) -- an @font-face rule is still parsed (cheap, no
       network), but never fetched: font-family falls through to a system or bundled font
       exactly as it does when the page has no @font-face at all. Nonzero: the first
       loadable src in each @font-face rule is fetched and decoded, and font-family can
       match it by name -- see
       architecture/feasible/application/fonts_solution/fonts_solution.md. */
    bool render_fonts;
} dbj_config_t;

extern dbj_config_t dbj_config;

constexpr int semver_str_size = 32;

/* App semver -- set once by main.c's semver_constructor, before main()
   runs. Not read from speculator.ini: a build-time constant, not a
   runtime setting. */
extern char SPECULATOR_SEMVER_STR[semver_str_size];

/* Not read from speculator.ini: a build-time constant, same reasoning
   as SPECULATOR_SEMVER_STR. */
constexpr char SPECULATOR_COPYRIGHT[] = "dbj at dbj dot org";

/* The most tabs the browser ever holds open at once -- an item count, not
   a memory budget (see architecture/feasible/application/application_structure/
   application_structure.md), not a per-run setting, so it lives here, not
   in speculator.ini. tab_bar_add() enforces it against tab_bar_t's tab count.

   Debug builds get 512, chosen specifically to sit above load_local_tests's
   own worst case (up to 64 rounds * 5 pages = 320 tabs, see
   dbj_config_t::load_local_tests above), so hitting this cap during a
   debug/stress run is itself a bug worth the loud DBJ_FATAL_LOG exit (see
   tab_bar_add's "no free tab slot" path, src/browser/tabbar.c) rather than
   something to size around. Release builds get 128: plenty for a human
   opening tabs by hand, and small enough that the array's whole backing
   store is a trivial, fixed amount of memory regardless of what tab_t
   or page_t end up costing. */
#if DBJ_DEBUG_BUILD
constexpr int max_tabs = 512;
#else
constexpr int max_tabs = 128;
#endif

/* Call once, before anything logs -- the very first statement of
   main(), so every DBJ_LOG/DBJ_ERR_LOG call anywhere in the program,
   including the very first one, sees the real config. */
void dbj_config_load(void);
