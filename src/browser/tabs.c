#include "browser/tabs.h"
#include "HTML/parser.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_tab_pool.h"

#include <dbj_defer.h>

#include <stdatomic.h>

Tab *tabHead = nullptr;
Tab *tabTail = nullptr;
Tab *currentTab = nullptr;
Tab *hoveredCloseTab = nullptr;
int tabOffset = 0;

struct TabLoad
{
    Tab page;
    SDL_Thread *thread;
    atomic_bool cancelled;
    atomic_bool finished;
    struct TabLoad *next;
};

static TabLoad *cancelledLoads;

static void cancelTabLoad(Tab *tab)
{
    TabLoad *load = tab->load;
    if (load)
    {
        tab->load = nullptr;
        atomic_store(&load->cancelled, 1);
        load->next = cancelledLoads;
        cancelledLoads = load;
    }
}

static void finishTabLoad(TabLoad *load, Tab *tab)
{
    defer { free(load->page.src); free(load); }

    SDL_WaitThread(load->thread, nullptr);
    if (tab)
    {
        tab->DOM = load->page.DOM;
        tab->CSOM = load->page.CSOM;
        tab->LAYOUT = load->page.LAYOUT;
        tab->layoutAllocations = load->page.layoutAllocations;
        tab->stylenodes = load->page.stylenodes;
        tab->titleSurface = load->page.titleSurface;
        tab->MAXHEIGHT = load->page.MAXHEIGHT;
        /* load->page had its own pool, created before the background
           thread started (TLSF is not thread-safe, so the load and
           the live tab can never share one). The tab's previous pool
           was already torn down by freePage when it was sent back to
           TAB_UNINITIALIZED, but destroy defensively anyway before
           taking ownership of the freshly loaded one. */
        tabPoolDestroy(&tab->pool, &tab->poolBlock);
        tab->pool = load->page.pool;
        tab->poolBlock = load->page.poolBlock;
        tab->load = nullptr;
        tab->state = TAB_READY;
    }
    else
    {
        freePage(&load->page);
    }
}

static void collectCancelledLoads(int wait)
{
    TabLoad **next = &cancelledLoads;
    while (*next)
    {
        TabLoad *load = *next;
        if (wait || atomic_load(&load->finished))
        {
            *next = load->next;
            finishTabLoad(load, nullptr);
        }
        else
        {
            next = &load->next;
        }
    }
}

void updateTabLoads(void)
{
    for (Tab *tab = tabHead; tab; tab = tab->next)
    {
        if (tab->load && atomic_load(&tab->load->finished))
            finishTabLoad(tab->load, tab);
    }
    collectCancelledLoads(0);
}

static void pushHistory(char ***stack, int *count, int *cap, char *url)
{
    int taken = 0;
    defer { if (!taken) free(url); }

    if (*count == *cap)
    {
        int newCap = *cap ? *cap * 2 : 8;
        char **grown = realloc(*stack, newCap * sizeof(char *));
        if (!grown)
            return;
        *stack = grown;
        *cap = newCap;
    }
    taken = 1;
    (*stack)[(*count)++] = url;
}

static char *popHistory(char **stack, int *count)
{
    if (*count == 0)
        return nullptr;
    return stack[--(*count)];
}

static void clearHistory(char **stack, int *count)
{
    for (int i = 0; i < *count; i++)
        free(stack[i]);
    *count = 0;
}

static void destroyTab(Tab *tab)
{
    cancelTabLoad(tab);
    freePage(tab);
    free(tab->src);
    clearHistory(tab->backStack, &tab->backCount);
    free(tab->backStack);
    clearHistory(tab->forwardStack, &tab->forwardCount);
    free(tab->forwardStack);
    SDL_DestroyTexture(tab->titleTexture);
    SDL_DestroyTexture(tab->logoTexture);
    free(tab);
}

static SDL_Texture *loadTabTexture(SDL_Surface *surface)
{
    if (!surface)
        return nullptr;
    defer { SDL_FreeSurface(surface); }
    return SDL_CreateTextureFromSurface(renderer, surface);
}

void addTab(const char *title, const char *logoSrc)
{
    Tab *tab = calloc(1, sizeof(*tab));
    if (!tab)
    {
        DBJ_ERR_LOG("addTab: failed to allocate tab");
        return;
    }

    tab->state = TAB_UNINITIALIZED;
    tab->titleTexture = loadTabTexture(TTF_RenderUTF8_Blended(poppins_bold, title, tab_fg));
    if (!tab->titleTexture)
    {
        DBJ_ERR_LOG("addTab: failed to create title texture: %s", SDL_GetError());
        destroyTab(tab);
        return;
    }

    tab->faviconColor.r = rand() % 255;
    tab->faviconColor.g = rand() % 255;
    tab->faviconColor.b = rand() % 255;
    tab->faviconColor.a = 255;

    if (logoSrc && *logoSrc)
    {
        tab->logoTexture = loadTabTexture(IMG_Load(logoSrc));
        if (!tab->logoTexture)
        {
            DBJ_ERR_LOG("addTab: failed to load logo '%s': %s", logoSrc, IMG_GetError());
            destroyTab(tab);
            return;
        }
    }

    tab->src = calloc(1, 1);
    if (!tab->src)
    {
        DBJ_ERR_LOG("addTab: failed to allocate URL");
        destroyTab(tab);
        return;
    }
    tab->state = TAB_READY;

    tab->prev = tabTail;
    if (tabTail)
        tabTail->next = tab;
    else
        tabHead = tab;
    tabTail = tab;
    currentTab = tab;

    DBJ_LOG("addTab: new tab ready, title='%s'", title);
}

void navigateTab(Tab *tab, char *url)
{
    int taken = 0;
    defer { if (!taken) free(url); }

    if (!tab || !url || (tab->load && strcmp(url, tab->src) == 0))
        return;

    pushHistory(&tab->backStack, &tab->backCount, &tab->backCap, tab->src);
    clearHistory(tab->forwardStack, &tab->forwardCount);

    cancelTabLoad(tab);
    freePage(tab);
    taken = 1;
    tab->src = url;
    tab->state = TAB_UNINITIALIZED;
}

void goBackTab(Tab *tab)
{
    if (!tab || tab->backCount == 0)
        return;

    char *prevURL = popHistory(tab->backStack, &tab->backCount);
    pushHistory(&tab->forwardStack, &tab->forwardCount, &tab->forwardCap, tab->src);

    cancelTabLoad(tab);
    freePage(tab);
    tab->src = prevURL;
    tab->state = TAB_UNINITIALIZED;
}

void goForwardTab(Tab *tab)
{
    if (!tab || tab->forwardCount == 0)
        return;

    char *nextURL = popHistory(tab->forwardStack, &tab->forwardCount);
    pushHistory(&tab->backStack, &tab->backCount, &tab->backCap, tab->src);

    cancelTabLoad(tab);
    freePage(tab);
    tab->src = nextURL;
    tab->state = TAB_UNINITIALIZED;
}

void reloadTab(Tab *tab)
{
    if (!tab)
        return;

    cancelTabLoad(tab);
    freePage(tab);
    tab->state = TAB_UNINITIALIZED;
}

static int loadTab(void *arg)
{
    TabLoad *load = arg;
    char *source = fetchUrlSync(load->page.src, &load->cancelled);
    defer { free(source); }
    createDOM(source, &load->page, &load->cancelled);
    atomic_store(&load->finished, 1);
    return 0;
}

void startTabLoad(Tab *tab)
{
    if (tab->state != TAB_UNINITIALIZED)
        return;

    if (!tab->src || !tab->src[0])
    {
        tab->state = TAB_READY;
        return;
    }

    TabLoad *load = calloc(1, sizeof(*load));
    if (!load)
        return;
    int ok = 0;
    defer { if (!ok) free(load); }

    load->page.src = strdup(tab->src);
    if (!load->page.src)
        return;
    defer { if (!ok) free(load->page.src); }

    if (!tabPoolCreate(&load->page.pool, &load->page.poolBlock))
        return;
    defer { if (!ok) tabPoolDestroy(&load->page.pool, &load->page.poolBlock); }

    atomic_init(&load->cancelled, 0);
    atomic_init(&load->finished, 0);
    load->thread = SDL_CreateThread(loadTab, "page loader", load);
    if (!load->thread)
        return;

    ok = 1;
    tab->load = load;
    tab->state = TAB_LOADING;
}

void closeTab(Tab *tab)
{
    if (tab == nullptr)
        return;

    if (hoveredCloseTab == tab)
        hoveredCloseTab = nullptr;

    if (tab->prev)
    {
        tab->prev->next = tab->next;
    }
    else
    {
        tabHead = tab->next;
    }

    if (tab->next)
    {
        tab->next->prev = tab->prev;
        if (currentTab == tab)
            currentTab = tab->next;
    }
    else
    {
        tabTail = tab->prev;
        if (currentTab == tab)
            currentTab = tab->prev;
    }

    if (!tab->next && !tab->prev)
    {
        currentTab = nullptr;
    }

    destroyTab(tab);
}

int maxTabOffset(void)
{
    int count = 0;
    for (Tab *tab = tabHead; tab; tab = tab->next)
        count++;

    int tabsWidth = count * (TAB_WIDTH + 2 * BORDER_PADDING);
    int visibleWidth = (WINDOW_W - BORDER_PADDING * 8 - 3 * BORDER_ICON_H) - MENU_BUTTON_WIDTH;

    int max = tabsWidth - visibleWidth;
    return max > 0 ? max : 0;
}

void clearTabs(void)
{
    while (tabHead)
        closeTab(tabHead);
    collectCancelledLoads(1);
    tabOffset = 0;
}
