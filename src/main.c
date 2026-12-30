#include "css/system_fonts.h"
#include "browser/events.h"
#include "browser/tabs.h"
#include "browser/app_t.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include "dbj_version_gen.h"

#include <dbj_alloc.h>
#include <dbj_required_compile_time.h>
#include <utils/dbj_exe_dir.h>

#include <stdio.h>
#include <string.h>

char SPECULATOR_SEMVER_STR[semver_str_size];

__attribute__((constructor))
static void semver_constructor(void)
{
    snprintf(SPECULATOR_SEMVER_STR, sizeof SPECULATOR_SEMVER_STR, "%s", SPECULATOR_SEMVER_STR_LITERAL);
}

static void draw_frame(void)
{
    update_tab_loads();
    update_window_size();

    int maxOffset = max_tab_offset();
    if (tab_offset > maxOffset)
        tab_offset = maxOffset;

    sync_address_bar_text();

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderClear(renderer);

    render_page(current_tab());
    draw_border(tab_offset);
    draw_search_bar();
    render_setting();
    draw_context_menu();
    draw_status_bar();

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderPresent(renderer);
    SDL_Delay(16);
}

int main(int argc, char *argv[static argc + 1])
{
    if (argc > 1 && strcmp(argv[1], "--version") == 0)
    {
        printf("%s\n", SPECULATOR_SEMVER_STR);
        return 0;
    }

    // assets/ and pages/ are opened throughout src/ relative to the repo
    // root; bin/speculator_dbg only sees them if its cwd is made to match,
    // regardless of where it was launched from.
    dbj_chdir_project_root();

    dbj_config_load();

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
        return -1;
    }

    network_init();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

#if DBJ_DEBUG_BUILD
    if (dbj_config.load_local_tests <= 0)
#endif
    {
        add_tab("Home", "");
        if (dbj_config.home_url[0])
        {
            char *homeCopy = DBJ_STRDUP(dbj_config.home_url);
            if (homeCopy)
            {
                navigate_tab(current_tab(), homeCopy);
                start_tab_load(current_tab());
            }
        }
    }

#if DBJ_DEBUG_BUILD
    // speculator.ini's load_local_tests: pages/'s five rendering-feature
    // test pages, each in its own tab, repeated this many times -- see
    // pages/chapter.html for what each one exercises.
    static const char *const localTestPages[] = {
        "box_model", "linked_stylesheet", "selectors", "text_wrapping", "flex_layout"};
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
            add_tab(localTestPages[pageIndex], "");

            char url[64];
            snprintf(url, sizeof url, "file://pages/%s.html", localTestPages[pageIndex]);
            char *urlCopy = DBJ_STRDUP(url);
            if (urlCopy)
            {
                navigate_tab(current_tab(), urlCopy);
                start_tab_load(current_tab());
            }
        }
#endif

    bool running = true;
    SDL_Event event;
    while (running)
    {
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT ||
                (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
            {
                running = false;
                break;
            }
            handle_event(event, &running);
        }

        if (!running)
            break;
        if (!current_tab())
            running = false;
        draw_frame();
    }

    SDL_HideWindow(window);
    clear_tabs();
    network_shutdown();
    shutdown_renderer();

    size_t capacityBytes = dbj_alloc_capacity_bytes();
    size_t peakUsedBytes = dbj_alloc_peak_used_bytes();
    double peakUsedPercent = capacityBytes ? (100.0 * (double)peakUsedBytes / (double)capacityBytes) : 0.0;
    DBJ_LOG("%s heap usage: peak %zu of %zu bytes (%.1f%%) -- raise %s in speculator.ini if this is close to 100%%",
            dbj_alloc_name(), peakUsedBytes, capacityBytes, peakUsedPercent,
            useArena ? "speculator_arena" : "speculator_memory");

    dbj_alloc_shutdown();
    return 0;
}
