#include "browser/tabs.h"
#include "browser/font_faces.h"
#include "browser/pictures.h"
#include "html/parser.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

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
    Uint32 startTicks;
    struct TabLoad *next;
};

static TabLoad *cancelledLoads;

/* How long a page load may run before updateTabLoads warns the user in
   the status bar (set_status_message) instead of leaving them staring at
   a blank tab with nothing but speculator.log to explain why. */
constexpr Uint32 slowLoadWarnMs = 5000;

static void cancelTabLoad(Tab *tab)
{
    cancelPictures(tab);
    cancelFontFaces(tab);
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
    defer { DBJ_FREE(load->page.src); DBJ_FREE(load); }

    SDL_WaitThread(load->thread, nullptr);
    if (tab)
    {
        tab->source = load->page.source;
        tab->DOM = load->page.DOM;
        tab->CSOM = load->page.CSOM;
        tab->media = load->page.media;
        tab->fittedWidth = load->page.fittedWidth;
        tab->fittedHeight = load->page.fittedHeight;
        tab->LAYOUT = load->page.LAYOUT;
        tab->layoutAllocations = load->page.layoutAllocations;
        tab->stylenodes = load->page.stylenodes;
        tab->titleSurface = load->page.titleSurface;
        tab->MAXHEIGHT = load->page.MAXHEIGHT;
        /* DOM nodes above point their css_font_family.systemFontPath straight into this --
           load->page is about to be freed, so it has to move, not just be read from. */
        tab->fontCache = load->page.fontCache;
        /* Same reason: these are the page's own @font-face rules, not yet fetched. */
        tab->fontFaces = load->page.fontFaces;
        tab->load = nullptr;
        tab->state = TAB_READY;
        startPictures(tab);
        startFontFaces(tab);
    }
    else
    {
        free_page(&load->page);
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
    bool slowLoad = false;
    for (Tab *tab = tabHead; tab; tab = tab->next)
    {
        updatePictures(tab);
        updateFontFaces(tab);
        if (!tab->load)
            continue;
        if (atomic_load(&tab->load->finished))
            finishTabLoad(tab->load, tab);
        else if (SDL_GetTicks() - tab->load->startTicks > slowLoadWarnMs)
            slowLoad = true;
    }
    collectCancelledLoads(0);
    collectCancelledPictures(false);
    collectCancelledFontFaces(false);
    set_status_message(slowLoad ? "This page is taking longer than usual to load..." : nullptr, slowLoad);
}

static void pushHistory(char ***stack, int *count, int *cap, char *url)
{
    int taken = 0;
    defer { if (!taken) DBJ_FREE(url); }

    if (*count == *cap)
    {
        int newCap = *cap ? *cap * 2 : 8;
        char **grown = DBJ_REALLOC(*stack, newCap * sizeof(char *));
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
        DBJ_FREE(stack[i]);
    *count = 0;
}

static void destroyTab(Tab *tab)
{
    cancelTabLoad(tab);
    free_page(tab);
    DBJ_FREE(tab->src);
    clearHistory(tab->backStack, &tab->backCount);
    DBJ_FREE(tab->backStack);
    clearHistory(tab->forwardStack, &tab->forwardCount);
    DBJ_FREE(tab->forwardStack);
    SDL_DestroyTexture(tab->titleTexture);
    SDL_DestroyTexture(tab->logoTexture);
    DBJ_FREE(tab);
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
    Tab *tab = DBJ_CALLOC(1, sizeof(*tab));
    if (!tab)
    {
        DBJ_ERR_LOG("addTab: failed to allocate tab");
        return;
    }

    tab->state = TAB_UNINITIALIZED;
    dbj_ttf_lock();
    SDL_Surface *titleSurface = TTF_RenderUTF8_Blended(poppins_bold, title, tab_fg);
    dbj_ttf_unlock();
    tab->titleTexture = loadTabTexture(titleSurface);
    if (!tab->titleTexture)
    {
        DBJ_ERR_LOG("addTab: failed to create title texture: %s", SDL_GetError());
        destroyTab(tab);
        return;
    }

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

    tab->src = DBJ_CALLOC(1, 1);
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
    defer { if (!taken) DBJ_FREE(url); }

    if (!tab || !url || (tab->load && strcmp(url, tab->src) == 0))
        return;

    pushHistory(&tab->backStack, &tab->backCount, &tab->backCap, tab->src);
    clearHistory(tab->forwardStack, &tab->forwardCount);

    cancelTabLoad(tab);
    free_page(tab);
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
    free_page(tab);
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
    free_page(tab);
    tab->src = nextURL;
    tab->state = TAB_UNINITIALIZED;
}

void reloadTab(Tab *tab)
{
    if (!tab)
        return;

    cancelTabLoad(tab);
    free_page(tab);
    tab->state = TAB_UNINITIALIZED;
}

static int loadTab(void *arg)
{
    TabLoad *load = arg;
    defer { networkThreadEnd(); }
    char *source = fetchUrlSync(load->page.src, &load->cancelled);
    create_dom(source, &load->page, &load->cancelled);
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

    TabLoad *load = DBJ_CALLOC(1, sizeof(*load));
    if (!load)
        return;
    int ok = 0;
    defer { if (!ok) DBJ_FREE(load); }

    load->page.src = DBJ_STRDUP(tab->src);
    if (!load->page.src)
        return;
    defer { if (!ok) DBJ_FREE(load->page.src); }

    atomic_init(&load->cancelled, 0);
    atomic_init(&load->finished, 0);
    load->startTicks = SDL_GetTicks();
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
    int tabsWidth = 0;
    for (Tab *tab = tabHead; tab; tab = tab->next)
        tabsWidth += tabWidth(tab) + 2 * BORDER_PADDING;

    int visibleWidth = (WINDOW_W - BORDER_PADDING * 8 - 3 * BORDER_ICON_H) - MENU_BUTTON_WIDTH;

    int max = tabsWidth - visibleWidth;
    return max > 0 ? max : 0;
}

int tabWidth(const Tab *tab)
{
    int textWidthPx = 0, textHeightPx = 0;
    if (tab->titleTexture)
        SDL_QueryTexture(tab->titleTexture, nullptr, nullptr, &textWidthPx, &textHeightPx);

    int maxTextWidthPx = TAB_WIDTH - 40 - FAVICON_WIDTH;
    if (textWidthPx > maxTextWidthPx)
        textWidthPx = maxTextWidthPx;

    int scaledTextWidth = textHeightPx > 0
        ? (int)((textWidthPx + 0.0) / textHeightPx * (BORDER_ICON_H + 4.5))
        : textWidthPx;

    int overhead = FAVICON_WIDTH + BORDER_ICON_H + BORDER_PADDING * 9;
    int width = scaledTextWidth + overhead;

    return width > TAB_WIDTH ? TAB_WIDTH : width;
}

void clearTabs(void)
{
    while (tabHead)
        closeTab(tabHead);
    collectCancelledLoads(1);
    collectCancelledPictures(true);
    collectCancelledFontFaces(true);
    tabOffset = 0;
}
