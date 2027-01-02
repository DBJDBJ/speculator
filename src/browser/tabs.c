#include "browser/tabs.h"
#include "browser/tabbar.h"
#include "browser/app_t.h"
#include "browser/page.h"
#include "browser/font_faces.h"
#include "browser/pictures.h"
#include "browser/wake.h"
#include "html/parser.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "renderer/help_page.h"
#include "renderer/page_view_tool.h"
#include <dbj_log.h>
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdatomic.h>
#include <string.h>

tab_t *hovered_close_tab = nullptr;
int tab_offset = 0;

struct tab_load
{
    int pageIndex; /* reserved in app_instance()->pages before the thread starts;
                       load_tab builds create_dom directly into pages.items[pageIndex]
                       -- no staging copy, so nothing it resolves (e.g. a system font's
                       path into page_t's own fontCache) ever needs to survive a move */
    char *src; /* the loader thread's own copy of the tab's src, read-only while it runs --
                  never the live tab_t::src, which the main thread could mutate meanwhile */
    cache_reason_t reason;
    SDL_Thread *thread;
    atomic_bool cancelled;
    atomic_bool finished;
    Uint32 startTicks;
    struct tab_load *next;
};

static tab_load *cancelled_loads;

/* How long a page load may run before update_tab_loads warns the user in
   the status bar (set_status_message) instead of leaving them staring at
   a blank tab with nothing but speculator.log to explain why. */
constexpr Uint32 slowLoadWarnMs = 5000;

static void cancel_tab_load(tab_t *tab)
{
    cancel_pictures(tab);
    cancel_font_faces(tab);
    tab_load *load = tab->load;
    if (load)
    {
        tab->load = nullptr;
        atomic_store(&load->cancelled, 1);
        load->next = cancelled_loads;
        cancelled_loads = load;
    }
}

static void finish_tab_load(tab_load *load, tab_t *tab)
{
    defer { DBJ_FREE(load->src); DBJ_FREE(load); }

    SDL_WaitThread(load->thread, nullptr);
    if (tab)
    {
        /* load_tab already built create_dom directly into pages->items[load->pageIndex]
           -- publishing it is just handing the tab the index, no copy. */
        tab->pageIndex = load->pageIndex;
        tab->load = nullptr;
        tab->pageState = PAGE_READY;
        start_pictures(tab);
        start_font_faces(tab);
    }
    else
    {
        /* cancelled: nobody will ever read this page -- release the slot
           reserved for it instead of leaving it allocated forever. */
        page_array_release(&app_instance()->pages, load->pageIndex);
    }
}

static void collect_cancelled_loads(int wait)
{
    tab_load **next = &cancelled_loads;
    while (*next)
    {
        tab_load *load = *next;
        if (wait || atomic_load(&load->finished))
        {
            *next = load->next;
            finish_tab_load(load, nullptr);
        }
        else
        {
            next = &load->next;
        }
    }
}

static void start_tab_load(tab_t *tab);

void update_tab_loads(void)
{
    tab_bar_t *bar = tab_bar_instance();
    bool slowLoad = false;
    int openTabs = 0;
    for (tab_t *tab = tab_bar_first(bar); tab; tab = tab_bar_next(bar, tab))
    {
        openTabs++;
        update_pictures(tab);
        update_font_faces(tab);
        if (!tab->load)
            continue;
        if (atomic_load(&tab->load->finished))
            finish_tab_load(tab->load, tab);
        else if (SDL_GetTicks() - tab->load->startTicks > slowLoadWarnMs)
            slowLoad = true;
    }
    collect_cancelled_loads(0);
    collect_cancelled_pictures(false);
    collect_cancelled_font_faces(false);

    /* last, so a page slot a cancelled load just gave back can be used at once */
    for (tab_t *tab = tab_bar_first(bar); tab; tab = tab_bar_next(bar, tab))
        start_tab_load(tab);

    /* Low tab-capacity outranks the slow-load message -- set_status_message
       has one slot, so only one of these can show at a time, and running
       out of tabs entirely is the more urgent thing to know about. */
    bool lowCapacity = openTabs * 10 >= max_tabs * 9;
    const char *message = lowCapacity
        ? "Running low on free tabs"
        : slowLoad ? "This page is taking longer than usual to load..." : nullptr;
    set_status_message(message, lowCapacity || slowLoad);
}

static void push_history(char ***stack, int *count, int *cap, char *url)
{
    bool taken = false;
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
    taken = true;
    (*stack)[(*count)++] = url;
}

[[nodiscard]] static char *pop_history(char **stack, int *count)
{
    if (*count == 0)
        return nullptr;
    return stack[--(*count)];
}

static void clear_history(char **stack, int *count)
{
    for (int i = 0; i < *count; i++)
        DBJ_FREE(stack[i]);
    *count = 0;
}

tab_t *tab_array_get_next_free(tab_array_t *array)
{
    for (int index = 0; index < array->count; index++)
        if (array->items[index].free)
        {
            array->items[index] = (tab_t){.pageIndex = -1};
            return &array->items[index];
        }

    if (array->capacity == 0)
    {
        array->items = DBJ_CALLOC(max_tabs, sizeof(*array->items));
        if (!array->items)
        {
            DBJ_FATAL_LOG("Out of memory: tab_array_get_next_free: failed to allocate %d tab_t slots", max_tabs);
            exit(1);
        }
        array->capacity = max_tabs;
    }

    if (array->count >= array->capacity)
        return nullptr;

    tab_t *tab = &array->items[array->count++];
    *tab = (tab_t){.pageIndex = -1};
    return tab;
}

void tab_array_remove(tab_array_t *array, int index)
{
    tab_t *tab = &array->items[index];
    if (tab->free)
    {
        DBJ_WARN_LOG("tab_array_remove: slot %d is already free -- double tab_bar_close()?", index);
        return;
    }
    tab_release(tab);
    tab->free = true;
}

/* Releases tab's page (if it has one) and resets pageIndex to -1 -- the
   tab_t-level counterpart to page_array_release, which only knows indices. */
static void release_tab_page(tab_t *tab)
{
    if (tab->pageIndex < 0)
        return;
    page_array_release(&app_instance()->pages, tab->pageIndex);
    tab->pageIndex = -1;
}

void tab_release(tab_t *tab)
{
    cancel_tab_load(tab);
    release_tab_page(tab);
    DBJ_FREE(tab->src);
    clear_history(tab->backStack, &tab->backCount);
    DBJ_FREE(tab->backStack);
    clear_history(tab->forwardStack, &tab->forwardCount);
    DBJ_FREE(tab->forwardStack);
    SDL_DestroyTexture(tab->titleTexture);
    SDL_DestroyTexture(tab->logoTexture);
}

[[nodiscard]] static SDL_Texture *load_tab_texture(SDL_Surface *surface)
{
    defer { SDL_FreeSurface(surface); }
    return SDL_CreateTextureFromSurface(renderer_instance()->renderer, surface);
}

bool fill_new_tab(tab_t *tab, const char *title, const char *logoSrc)
{
    dbj_ttf_lock();
    SDL_Surface *titleSurface = TTF_RenderUTF8_Blended(chrome_font_bold, title, tab_fg);
    dbj_ttf_unlock();
    if (!titleSurface)
    {
        DBJ_ERR_LOG("fill_new_tab: TTF_RenderUTF8_Blended failed for title '%s'", title);
        return false;
    }
    tab->titleTexture = load_tab_texture(titleSurface);
    if (!tab->titleTexture)
    {
        DBJ_ERR_LOG("fill_new_tab: failed to create title texture for '%s'", title);
        return false;
    }

    if (logoSrc && *logoSrc)
    {
        SDL_Surface *logoSurface = IMG_Load(logoSrc);
        if (!logoSurface)
        {
            DBJ_ERR_LOG("fill_new_tab: IMG_Load failed for '%s'", logoSrc);
            return false;
        }
        tab->logoTexture = load_tab_texture(logoSurface);
        if (!tab->logoTexture)
        {
            DBJ_ERR_LOG("fill_new_tab: failed to create logo texture for '%s'", logoSrc);
            return false;
        }
    }

    tab->src = DBJ_CALLOC(1, 1);
    if (!tab->src)
    {
        DBJ_ERR_LOG("fill_new_tab: out of memory allocating tab->src");
        return false;
    }

    /* no page yet: start_tab_load reserves one, and waits when none is free */
    tab->pageState = PAGE_NONE;
    return true;
}

void navigate_tab(tab_t *tab, char *url)
{
    bool taken = false;
    defer { if (!taken) DBJ_FREE(url); }

    if (!tab || !url || (tab->load && strcmp(url, tab->src) == 0))
        return;

    page_view_reset(); /* a new page to judge, not the one Page View was showing */
    push_history(&tab->backStack, &tab->backCount, &tab->backCap, tab->src);
    clear_history(tab->forwardStack, &tab->forwardCount);

    cancel_tab_load(tab);
    release_tab_page(tab);
    taken = true;
    tab->src = url;
    tab->reason = CACHE_VISIT;
    tab->pageState = PAGE_NONE;
}

void go_back_tab(tab_t *tab)
{
    if (!tab || tab->backCount == 0)
        return;

    char *prevURL = pop_history(tab->backStack, &tab->backCount);
    push_history(&tab->forwardStack, &tab->forwardCount, &tab->forwardCap, tab->src);

    cancel_tab_load(tab);
    release_tab_page(tab);
    tab->src = prevURL;
    tab->reason = CACHE_HISTORY;
    tab->pageState = PAGE_NONE;
}

void go_forward_tab(tab_t *tab)
{
    if (!tab || tab->forwardCount == 0)
        return;

    char *nextURL = pop_history(tab->forwardStack, &tab->forwardCount);
    push_history(&tab->backStack, &tab->backCount, &tab->backCap, tab->src);

    cancel_tab_load(tab);
    release_tab_page(tab);
    tab->src = nextURL;
    tab->reason = CACHE_HISTORY;
    tab->pageState = PAGE_NONE;
}

void reload_tab(tab_t *tab)
{
    if (!tab)
        return;

    cancel_tab_load(tab);
    release_tab_page(tab);
    tab->reason = CACHE_RELOAD;
    tab->pageState = PAGE_NONE;
}

/* speculator://help has nothing to fetch -- a fresh heap copy of the
   embedded bytes, in the same "caller owns it, create_dom() takes it
   over" shape fetch_url_sync()'s own results already have. */
[[nodiscard]] static char *load_help_page(void)
{
    size_t size = 0;
    const char *html = assets_help_page_html(&size);
    char *copy = DBJ_MALLOC(size + 1);
    if (!copy)
        return nullptr;
    memcpy(copy, html, size);
    copy[size] = '\0';
    return copy;
}

static int load_tab(void *arg)
{
    tab_load *load = arg;
    defer { network_thread_end(); }
    char *source = strcmp(load->src, HELP_PAGE_URL) == 0
        ? load_help_page()
        : fetch_url_sync(load->src, load->reason, &load->cancelled);
    /* items[] directly, not page_at(): that also reads pages.count, which the
       main thread may be changing meanwhile. items itself never moves. */
    page_t *page = &app_instance()->pages.items[load->pageIndex];
    page->create_dom(source, page, load->src, load->reason, &load->cancelled);
    atomic_store(&load->finished, 1);
    wake_post(); /* the main loop may be asleep in SDL_WaitEvent -- wake it to notice */
    return 0;
}

static void start_tab_load(tab_t *tab)
{
    if (tab->pageState != PAGE_NONE)
        return;

    if (!tab->src || !tab->src[0])
    {
        tab->pageIndex = page_array_get_next_free(&app_instance()->pages);
        if (tab->pageIndex < 0)
            return; /* cancelled loads still hold slots; tried again next frame */
        tab->pageState = PAGE_READY;
        return;
    }

    tab_load *load = DBJ_CALLOC(1, sizeof(*load));
    if (!load)
        return;
    bool ok = false;
    defer { if (!ok) DBJ_FREE(load); }

    load->src = DBJ_STRDUP(tab->src);
    if (!load->src)
        return;
    defer { if (!ok) DBJ_FREE(load->src); }

    load->reason = tab->reason;
    load->pageIndex = page_array_get_next_free(&app_instance()->pages);
    if (load->pageIndex < 0)
        return; /* cancelled loads still hold slots; tried again next frame */
    defer { if (!ok) page_array_release(&app_instance()->pages, load->pageIndex); }

    atomic_init(&load->cancelled, 0);
    atomic_init(&load->finished, 0);
    load->startTicks = SDL_GetTicks();
    load->thread = SDL_CreateThread(load_tab, "page loader", load);
    if (!load->thread)
        return;

    ok = true;
    tab->load = load;
    tab->pageState = PAGE_LOADING;
}

int tab_width(const tab_t *tab)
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

void clear_tabs(void)
{
    tab_bar_release(tab_bar_instance()); /* closes every tab, frees tabs.items -- browser/tabbar.h */
    collect_cancelled_loads(1);
    collect_cancelled_pictures(true);
    collect_cancelled_font_faces(true);
    tab_offset = 0;
}
