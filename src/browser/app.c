#include "browser/app.h"
#include "browser/app_t.h"
#include "css/system_fonts.h"
#include "browser/events.h"
#include "browser/tabs.h"
#include "browser/tabbar.h"
#include "browser/searchbar.h"
#include "browser/wake.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include <dbj_log.h>
#include "utils/dbj_config.h"

#include "dbj_version_gen.h"

#include <dbj_alloc.h>
#include <dbj_required_compile_time.h>
#include <dbj_exe_dir.h>
#include <dbj_str_view.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>

char SPECULATOR_SEMVER_STR[semver_str_size] = SPECULATOR_SEMVER_STR_LITERAL;

static void draw_frame(void)
{
    update_tab_loads();
    update_window_size();

    tab_bar_t *bar = tab_bar_instance();
    tab_t *tab = tab_bar_current(bar);
    /* Layout, not drawing -- same readiness this used to gate render_page()'s own
       page->fit(page) call (src/renderer/page.c), moved here so it runs once, before
       anything is painted, per item 2.2 of CATEGORIZATION_AND_ORDERING.md. */
    if (tab && tab->src && tab->src[0] && tab->titleTexture && tab->pageState == PAGE_READY)
    {
        page_t *page = page_of(tab);
        page->fit(page);
    }

    int maxOffset = tab_bar_max_offset(bar);
    if (tab_offset > maxOffset)
        tab_offset = maxOffset;

    sync_address_bar_text();

    SDL_Renderer *renderer = renderer_instance()->renderer;

    /* Base clear color: shows through wherever nothing else paints this frame -- the empty-
       tab splash (draw_empty_page_splash(), src/renderer/page.c, returns before any page
       background fill) and, outside Page View's own gray margins, nothing else. Gray reads
       as "no content here," not "blank/still loading." */
    SDL_SetRenderDrawColor(renderer, 170, 170, 170, 255);
    SDL_RenderClear(renderer);

    render_page(tab);
    draw_border(tab_offset);
    draw_search_bar();
    render_setting();
    draw_context_menu();
    draw_status_bar();

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderPresent(renderer);
}

/* The two animations already in the renderer -- a blinking address-bar text
   cursor, a bouncing mark on a loading tab -- run on their own clock instead
   of because something changed, so the event-driven loop (below) cannot just
   sleep through them. This timer exists only while one of those is true, and
   is torn down the moment neither is: architecture/feasible/application/
   application_structure/application_structure.md. */
constexpr Uint32 animationTickMs = 50;

static SDL_TimerID animationTimer = 0;

static Uint32 animation_tick(Uint32 interval, void *)
{
    wake_post();
    return interval;
}

[[nodiscard]] static bool anything_animating(void)
{
    search_bar_t *search_bar = search_bar_instance();
    if (search_bar->r1 && !search_bar->selected)
        return true;
    if (status_notice_active())
        return true;
    tab_bar_t *bar = tab_bar_instance();
    for (tab_t *tab = tab_bar_first(bar); tab; tab = tab_bar_next(bar, tab))
        if (tab->pageState == PAGE_LOADING || tab->pictures)
            return true;
    return false;
}

static void sync_animation_timer(void)
{
    bool animating = anything_animating();
    if (animating && !animationTimer)
        animationTimer = SDL_AddTimer(animationTickMs, animation_tick, nullptr);
    else if (!animating && animationTimer)
    {
        SDL_RemoveTimer(animationTimer);
        animationTimer = 0;
    }
}

/* The one place the application is left, whatever caused it (the loop
   below breaking, for any reason) -- SDL/network/tab teardown, then the
   heap shutdown (which logs its own peak-usage line), always in this
   order, always exactly once. */
static void app_leave(void)
{
    if (animationTimer)
        SDL_RemoveTimer(animationTimer);

    SDL_HideWindow(renderer_instance()->window);
    clear_tabs();
    network_shutdown();
    shutdown_renderer();

    dbj_alloc_shutdown();
}

int app_run(int argc, char *argv[static argc + 1])
{
    if (argc > 1 && strcmp(argv[1], "--version") == 0)
    {
        printf("%s\n", SPECULATOR_SEMVER_STR);
        return EXIT_SUCCESS;
    }

    // Refuse a second instance: an exclusive, non-blocking flock on a lock
    // file beside the executable (same directory speculator.log uses).
    // Left open for the rest of this process's life -- inherited by the
    // detached child below, since flock locks belong to the open file
    // description fork() duplicates, not to either process by itself.
    char lockPath[DBJ_EXE_PATH_BUFFER_SIZE];
    dbj_exe_relative_path("speculator.lock", lockPath);
    int lockFile = open(lockPath, O_CREAT | O_RDWR, 0644);
    if (lockFile >= 0 && flock(lockFile, LOCK_EX | LOCK_NB) != 0)
    {
        fprintf(stderr, "speculator is already running\n");
        return EXIT_FAILURE;
    }

    // Detach from the launching shell so it gets its prompt back right away,
    // instead of blocking until this window closes -- whether run via
    // `make run` or invoked directly. A fork() failure just leaves it
    // running in the foreground as before; not fatal either way.
    pid_t child = fork();
    if (child > 0)
        _exit(EXIT_SUCCESS); /* parent: hand the shell back immediately */
    if (child == 0)
        setsid(); /* detach from the controlling terminal entirely */

    // assets/ and pages/ are opened throughout src/ relative to the repo
    // root; bin/speculator_dbg only sees them if its cwd is made to match,
    // regardless of where it was launched from.
    dbj_chdir_project_root();

    dbj_config_load();

    // speculator.log beside the executable, not the caller's cwd -- see
    // dbj_log.h's own doc comment. A parse-error DBJ_WARN_LOG/DBJ_FATAL_LOG
    // from dbj_config_load() itself, above, falls back to stdout/stderr
    // instead: the log's own truncate-vs-append choice comes from the
    // config that call just finished loading.
    char logPath[DBJ_EXE_PATH_BUFFER_SIZE];
    dbj_exe_relative_path("speculator.log", logPath);
    dbj_log_init(logPath, dbj_config.reset_log_on_start);

    // TLSF or ARENA, chosen by speculator.ini -- architecture/feasible/application/allocator_choice.md.
    constexpr size_t heapDefaultMegabytes = 64;
    bool useArena = dbj_config.speculator_arena_megabytes > 0;
    size_t heapMegabytes = useArena ? (size_t)dbj_config.speculator_arena_megabytes
        : dbj_config.speculator_memory_megabytes > 0 ? (size_t)dbj_config.speculator_memory_megabytes
        : heapDefaultMegabytes;
    dbj_alloc_init(useArena, heapMegabytes * 1024 * 1024);

    size_t availableRamMegabytes = dbj_alloc_available_ram_bytes() / (1024 * 1024);
    DBJ_LOG("speculator %s (%s) starting, %zu MB RAM available, %zu MB %s heap",
            SPECULATOR_SEMVER_STR, SPECULATOR_COPYRIGHT, availableRamMegabytes, heapMegabytes,
            dbj_alloc_name());

    // architecture/feasible/application/fonts_solution/fonts_solution.md, step 1.
    log_system_font_probe();

    srand(1000);
    if (!init_renderer())
    {
        shutdown_renderer();
        return EXIT_FAILURE;
    }

    network_init(dbj_config.cache_folders_max_size_megabytes);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    /* Before any tab exists, so every background thread it ever starts has
       somewhere to post its wake -- architecture/feasible/application/
       application_structure/application_structure.md. */
    wake_init();

    tab_bar_t *bar = tab_bar_instance();

#if DBJ_DEBUG_BUILD
    if (dbj_config.load_local_tests <= 0)
#endif
    {
        /* Left empty on purpose: no navigate_tab() here. render_page()
           (renderer/page.c) draws the splash image on an empty tab;
           the user reaches home_url by clicking the address bar's home
           icon (browser/events.c), not automatically at startup. */
        tab_ptr_result_t added = tab_bar_add(bar, "Home", "");
        if (DBJ_RESULT_IS_ERR(added))
            DBJ_WARN_LOG("tab_bar_add: %s", added.err.message);
    }

#if DBJ_DEBUG_BUILD
    // speculator.ini's load_local_tests: pages/'s six rendering-feature
    // test pages, each in its own tab, repeated this many times -- see
    // pages/chapter.html for what each one exercises.
    //
    static const dbj_str_view localTestPages[] = {
        DBJ_SS_INIT("box_model"), DBJ_SS_INIT("linked_stylesheet"), DBJ_SS_INIT("selectors"),
        DBJ_SS_INIT("text_wrapping"), DBJ_SS_INIT("flex_layout"), DBJ_SS_INIT("tablegrinder")};
    constexpr int localTestPageCount = sizeof(localTestPages) / sizeof(*localTestPages);
    if (dbj_config.load_local_tests > 0)
        DBJ_WARN_LOG("load_local_tests=%d will open %d tabs and load them concurrently against "
                 "a %zu MB %s heap; if pages fail to load, raise speculator_memory or "
                 "speculator_arena in speculator.ini",
                 dbj_config.load_local_tests, dbj_config.load_local_tests * localTestPageCount,
                 heapMegabytes, dbj_alloc_name());
    for (int round = 0; round < dbj_config.load_local_tests; round++)
        for (int pageIndex = 0; pageIndex < localTestPageCount; pageIndex++)
        {
            tab_ptr_result_t added = tab_bar_add(bar, localTestPages[pageIndex].data, "");
            if (DBJ_RESULT_IS_ERR(added))
            {
                DBJ_WARN_LOG("tab_bar_add: %s", added.err.message);
                continue;
            }

            char url[64];
            snprintf(url, sizeof url, "file://pages/%s.html", localTestPages[pageIndex].data);
            char *urlCopy = DBJ_STRDUP(url);
            if (urlCopy)
                navigate_tab(added.ok.my_value, urlCopy);
        }
#endif

    bool running = true;
    int exitCode = EXIT_SUCCESS;
    SDL_Event event;

    /* update_tab_loads() (inside draw_frame) is what starts the very first
       load -- Home, or load_local_tests' tabs -- so draw once before ever
       waiting, instead of sleeping forever with nothing yet to wake us. */
    draw_frame();
    sync_animation_timer();

    while (running)
    {
        if (!SDL_WaitEvent(&event))
        {
            /* Debug builds: DBJ_FATAL_LOG exits right here. Release builds
               only log, so the loop still has to stop itself, and stop
               with a failure code -- not fall through to app_leave() and
               a plain EXIT_SUCCESS as if nothing happened. app_leave()
               still runs either way: the cache database and the rest of
               teardown deserve an orderly close even when the loop itself
               broke, not a bare exit() that skips it. */
            DBJ_FATAL_LOG("app_run: SDL_WaitEvent failed: %s", SDL_GetError());
            exitCode = EXIT_FAILURE;
            break;
        }

        /* Drain whatever else is already queued before drawing, so a burst
           of several wakes -- input, a background thread's progress, the
           animation timer -- costs one redraw, not one each. */
        do
        {
            if (event.type == SDL_QUIT ||
                (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
            {
                running = false;
                break;
            }
            handle_event(event, &running);
        } while (running && SDL_PollEvent(&event));

        if (!running)
            break;
        if (!tab_bar_current(bar))
            running = false;

        draw_frame();
        sync_animation_timer();
    }

    app_leave();
    return exitCode;
}
