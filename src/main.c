#include "browser/events.h"
#include "browser/tabs.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

static void drawFrame(void)
{
    updateTabLoads();
    updateWindowSize();

    int maxOffset = maxTabOffset();
    if (tabOffset > maxOffset)
        tabOffset = maxOffset;

    syncAddressBarText();

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderClear(renderer);

    renderPage(currentTab);
    drawBorder(tabHead, tabOffset);
    drawSearchBar();
    renderSetting();
    drawContextMenu();

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderPresent(renderer);
    SDL_Delay(16);
}

int main(void)
{
    dbj_config_load();
    DBJ_LOG("speculator %s (%s) starting", dbj_config.semver, dbj_config.copyright);

    srand(1000);
    if (!initRenderer())
    {
        shutdownRenderer();
        return -1;
    }

    networkInit();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    addTab("New Tab", "");
    if (dbj_config.load_local_tests)
    {
        char *url = strdup("file://pages/chapter.html");
        if (url)
            navigateTab(currentTab, url);
    }

    int running = 1;
    SDL_Event event;
    while (running)
    {
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_QUIT ||
                (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
            {
                running = 0;
                break;
            }
            handleEvent(event, &running);
        }

        if (!running)
            break;
        if (!currentTab)
            running = 0;
        drawFrame();
    }

    SDL_HideWindow(window);
    clearTabs();
    networkShutdown();
    shutdownRenderer();
    return 0;
}
