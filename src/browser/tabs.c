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

tab_t *tab_head = nullptr;
tab_t *tab_tail = nullptr;
tab_t *current_tab = nullptr;
tab_t *hovered_close_tab = nullptr;
int tab_offset = 0;

struct tab_load
{
    tab_t page;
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
        start_pictures(tab);
        start_font_faces(tab);
    }
    else
    {
        free_page(&load->page);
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

void update_tab_loads(void)
{
    bool slowLoad = false;
    for (tab_t *tab = tab_head; tab; tab = tab->next)
    {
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
    set_status_message(slowLoad ? "This page is taking longer than usual to load..." : nullptr, slowLoad);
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

static void destroy_tab(tab_t *tab)
{
    cancel_tab_load(tab);
    free_page(tab);
    DBJ_FREE(tab->src);
    clear_history(tab->backStack, &tab->backCount);
    DBJ_FREE(tab->backStack);
    clear_history(tab->forwardStack, &tab->forwardCount);
    DBJ_FREE(tab->forwardStack);
    SDL_DestroyTexture(tab->titleTexture);
    SDL_DestroyTexture(tab->logoTexture);
    DBJ_FREE(tab);
}

[[nodiscard]] static SDL_Texture *load_tab_texture(SDL_Surface *surface)
{
    if (!surface)
        return nullptr;
    defer { SDL_FreeSurface(surface); }
    return SDL_CreateTextureFromSurface(renderer, surface);
}

void add_tab(const char *title, const char *logoSrc)
{
    tab_t *tab = DBJ_CALLOC(1, sizeof(*tab));
    if (!tab)
    {
        DBJ_ERR_LOG("add_tab: failed to allocate tab");
        return;
    }

    tab->state = TAB_UNINITIALIZED;
    dbj_ttf_lock();
    SDL_Surface *titleSurface = TTF_RenderUTF8_Blended(chrome_font_bold, title, tab_fg);
    dbj_ttf_unlock();
    tab->titleTexture = load_tab_texture(titleSurface);
    if (!tab->titleTexture)
    {
        DBJ_ERR_LOG("add_tab: failed to create title texture: %s", SDL_GetError());
        destroy_tab(tab);
        return;
    }

    if (logoSrc && *logoSrc)
    {
        tab->logoTexture = load_tab_texture(IMG_Load(logoSrc));
        if (!tab->logoTexture)
        {
            DBJ_ERR_LOG("add_tab: failed to load logo '%s': %s", logoSrc, IMG_GetError());
            destroy_tab(tab);
            return;
        }
    }

    tab->src = DBJ_CALLOC(1, 1);
    if (!tab->src)
    {
        DBJ_ERR_LOG("add_tab: failed to allocate URL");
        destroy_tab(tab);
        return;
    }
    tab->state = TAB_READY;

    tab->prev = tab_tail;
    if (tab_tail)
        tab_tail->next = tab;
    else
        tab_head = tab;
    tab_tail = tab;
    current_tab = tab;

    DBJ_LOG("add_tab: new tab ready, title='%s'", title);
}

void navigate_tab(tab_t *tab, char *url)
{
    bool taken = false;
    defer { if (!taken) DBJ_FREE(url); }

    if (!tab || !url || (tab->load && strcmp(url, tab->src) == 0))
        return;

    push_history(&tab->backStack, &tab->backCount, &tab->backCap, tab->src);
    clear_history(tab->forwardStack, &tab->forwardCount);

    cancel_tab_load(tab);
    free_page(tab);
    taken = true;
    tab->src = url;
    tab->state = TAB_UNINITIALIZED;
}

void go_back_tab(tab_t *tab)
{
    if (!tab || tab->backCount == 0)
        return;

    char *prevURL = pop_history(tab->backStack, &tab->backCount);
    push_history(&tab->forwardStack, &tab->forwardCount, &tab->forwardCap, tab->src);

    cancel_tab_load(tab);
    free_page(tab);
    tab->src = prevURL;
    tab->state = TAB_UNINITIALIZED;
}

void go_forward_tab(tab_t *tab)
{
    if (!tab || tab->forwardCount == 0)
        return;

    char *nextURL = pop_history(tab->forwardStack, &tab->forwardCount);
    push_history(&tab->backStack, &tab->backCount, &tab->backCap, tab->src);

    cancel_tab_load(tab);
    free_page(tab);
    tab->src = nextURL;
    tab->state = TAB_UNINITIALIZED;
}

void reload_tab(tab_t *tab)
{
    if (!tab)
        return;

    cancel_tab_load(tab);
    free_page(tab);
    tab->state = TAB_UNINITIALIZED;
}

static int load_tab(void *arg)
{
    tab_load *load = arg;
    defer { network_thread_end(); }
    char *source = fetch_url_sync(load->page.src, &load->cancelled);
    create_dom(source, &load->page, &load->cancelled);
    atomic_store(&load->finished, 1);
    return 0;
}

void start_tab_load(tab_t *tab)
{
    if (tab->state != TAB_UNINITIALIZED)
        return;

    if (!tab->src || !tab->src[0])
    {
        tab->state = TAB_READY;
        return;
    }

    tab_load *load = DBJ_CALLOC(1, sizeof(*load));
    if (!load)
        return;
    bool ok = false;
    defer { if (!ok) DBJ_FREE(load); }

    load->page.src = DBJ_STRDUP(tab->src);
    if (!load->page.src)
        return;
    defer { if (!ok) DBJ_FREE(load->page.src); }

    atomic_init(&load->cancelled, 0);
    atomic_init(&load->finished, 0);
    load->startTicks = SDL_GetTicks();
    load->thread = SDL_CreateThread(load_tab, "page loader", load);
    if (!load->thread)
        return;

    ok = true;
    tab->load = load;
    tab->state = TAB_LOADING;
}

void close_tab(tab_t *tab)
{
    if (tab == nullptr)
        return;

    if (hovered_close_tab == tab)
        hovered_close_tab = nullptr;

    if (tab->prev)
    {
        tab->prev->next = tab->next;
    }
    else
    {
        tab_head = tab->next;
    }

    if (tab->next)
    {
        tab->next->prev = tab->prev;
        if (current_tab == tab)
            current_tab = tab->next;
    }
    else
    {
        tab_tail = tab->prev;
        if (current_tab == tab)
            current_tab = tab->prev;
    }

    if (!tab->next && !tab->prev)
    {
        current_tab = nullptr;
    }

    destroy_tab(tab);
}

int max_tab_offset(void)
{
    int tabsWidth = 0;
    for (tab_t *tab = tab_head; tab; tab = tab->next)
        tabsWidth += tab_width(tab) + 2 * BORDER_PADDING;

    int visibleWidth = (WINDOW_W - BORDER_PADDING * 8 - 3 * BORDER_ICON_H) - MENU_BUTTON_WIDTH;

    int max = tabsWidth - visibleWidth;
    return max > 0 ? max : 0;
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
    while (tab_head)
        close_tab(tab_head);
    collect_cancelled_loads(1);
    collect_cancelled_pictures(true);
    collect_cancelled_font_faces(true);
    tab_offset = 0;
}
