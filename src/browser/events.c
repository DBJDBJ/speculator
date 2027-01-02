#include "browser/events.h"
#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "renderer/help_page.h"
#include "browser/tabs.h"
#include "browser/tabbar.h"
#include "browser/searchbar.h"
#include "browser/app_t.h"
#include "browser/page.h"
#include "browser/address_resolve.h"
#include "renderer/page_view_tool.h"
#include "html/parser.h"
#include "html/dom_node.h"
#include "network/network.h"
#include "utils/mouse.h"
#include <dbj_log.h>
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

static bool dragging_scrollbar = false;
static int drag_start_mouse_y = 0;
static int drag_start_scroll_y = 0;

/* Set by ask_exit_confirmation(), cleared by key_down()'s own y/n/Escape
   handling once the prompt is answered -- see ask_exit_confirmation below. */
static bool pendingExitConfirm = false;

/* One-level undo for the address bar: holds the text as it was just
   before the edit in progress, so Ctrl+Z can swap it back in (and,
   pressed again, swap forward -- a toggle rather than a full stack). */
static char *address_undo_text = nullptr;

/* search_bar.cursor is a byte offset; these step it a whole UTF-8
   codepoint at a time so Left/Right/Backspace never land inside a
   multi-byte character. */
[[nodiscard]] static size_t utf8_prev_boundary(const char *text, size_t pos)
{
    if (pos == 0)
        return 0;
    pos--;
    while (pos > 0 && (text[pos] & 0xC0) == 0x80)
        pos--;
    return pos;
}

[[nodiscard]] static size_t utf8_next_boundary(const char *text, size_t pos)
{
    size_t len = strlen(text);
    if (pos >= len)
        return len;
    pos++;
    while (pos < len && (text[pos] & 0xC0) == 0x80)
        pos++;
    return pos;
}

static void push_address_undo(void)
{
    search_bar_t *search_bar = search_bar_instance();
    char *copy = DBJ_STRDUP(search_bar->text ? search_bar->text : "");
    if (!copy)
        return;
    DBJ_FREE(address_undo_text);
    address_undo_text = copy;
}

static void update_address_texture(void)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;
    search_bar_t *search_bar = search_bar_instance();

    if (search_bar->text[0] == '\0')
    {
        SDL_DestroyTexture(search_bar->t2);
        search_bar->t2 = nullptr;
        search_bar->tw = 0;
        search_bar->th = search_bar->dth;
        search_bar->showSuggestions = true;
        search_bar->selectedSuggestion = -1;
        return;
    }

    dbj_ttf_lock();
    SDL_Surface *surface = TTF_RenderUTF8_Blended(chrome_font_regular, search_bar->text,
                                                  (SDL_Color){205, 205, 205, 255});
    dbj_ttf_unlock();
    if (!surface)
        return;
    defer { SDL_FreeSurface(surface); }

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroyTexture(search_bar->t2);
    search_bar->t2 = texture;
    search_bar->tw = surface->w;
    search_bar->th = surface->h;
    search_bar->showSuggestions = true;
    search_bar->selectedSuggestion = -1;
}

static tab_t *last_synced_tab = nullptr;
static const char *last_synced_src = nullptr;

void sync_address_bar_text(void)
{
    tab_t *tab = tab_bar_current(tab_bar_instance());
    if (!tab)
        return;

    if (tab == last_synced_tab && tab->src == last_synced_src)
        return;

    char *copy = DBJ_STRDUP(tab->src ? tab->src : "");
    if (!copy)
        return;

    last_synced_tab = tab;
    last_synced_src = tab->src;

    search_bar_t *search_bar = search_bar_instance();
    DBJ_FREE(search_bar->text);
    search_bar->text = copy;
    search_bar->r1 = false;
    search_bar->selected = false;
    search_bar->cursor = (int)strlen(copy);
    update_address_texture();
    search_bar->showSuggestions = false;
}

static void wheel(SDL_Event event, int mouseY)
{
    if (mouseY < BORDER_HEIGHT)
    {
        int scroll = event.wheel.y;

        if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
        {
            scroll = -scroll;
        }

        tab_offset -= scroll * 20;

        if (tab_offset < 0)
            tab_offset = 0;
    }
    else if (mouseY > 2 * BORDER_HEIGHT)
    {
        tab_t *tab = tab_bar_current(tab_bar_instance());
        page_t *page = tab ? page_of(tab) : nullptr;
        if (!page)
            return;

        int scroll = event.wheel.y;

        if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
        {
            scroll = -scroll;
        }

        page->scrollY -= scroll * 80;
        if (page->scrollY < 0)
            page->scrollY = 0;
    }
}

static void clear_search_bar_text(void)
{
    char *empty = DBJ_CALLOC(1, 1);
    if (!empty)
        return;
    search_bar_t *search_bar = search_bar_instance();
    DBJ_FREE(search_bar->text);
    search_bar->text = empty;
    SDL_DestroyTexture(search_bar->t2);
    search_bar->t2 = nullptr;
    search_bar->tw = 0;
    search_bar->th = search_bar->dth;
    search_bar->selected = false;
    search_bar->cursor = 0;
    search_bar->selectedSuggestion = -1;
}

static void text_input(SDL_Event event)
{
    SDL_Keymod mods = SDL_GetModState();
    search_bar_t *search_bar = search_bar_instance();
    if (search_bar->r1 && !(mods & KMOD_CTRL))
    {
        push_address_undo();
        if (search_bar->selected)
            clear_search_bar_text();

        size_t len = strlen(search_bar->text);
        size_t len2 = strlen(event.text.text);
        size_t cursor = (size_t)search_bar->cursor;
        if (cursor > len)
            cursor = len;
        char *txt = DBJ_MALLOC(len + len2 + 1);
        if (!txt)
            return;
        memcpy(txt, search_bar->text, cursor);
        memcpy(txt + cursor, event.text.text, len2);
        memcpy(txt + cursor + len2, search_bar->text + cursor, len - cursor + 1);
        DBJ_FREE(search_bar->text);
        search_bar->text = txt;
        search_bar->cursor = (int)(cursor + len2);
        update_address_texture();
    }
}

/* Address-bar edit actions, shared by their Ctrl+key shortcuts and by
   the address-bar right-click context menu. */
static void address_bar_select_all(void)
{
    search_bar_t *search_bar = search_bar_instance();
    if (search_bar->text && search_bar->text[0])
    {
        search_bar->selected = true;
        search_bar->cursor = (int)strlen(search_bar->text);
    }
}

static void address_bar_copy(void)
{
    search_bar_t *search_bar = search_bar_instance();
    if (search_bar->text)
        SDL_SetClipboardText(search_bar->text);
}

static void address_bar_cut(void)
{
    search_bar_t *search_bar = search_bar_instance();
    if (search_bar->text)
        SDL_SetClipboardText(search_bar->text);
    push_address_undo();
    clear_search_bar_text();
}

static void address_bar_paste(void)
{
    char *clip = SDL_GetClipboardText();
    defer { SDL_free(clip); }
    if (clip && clip[0])
    {
        push_address_undo();
        search_bar_t *search_bar = search_bar_instance();
        if (search_bar->selected)
            clear_search_bar_text();

        size_t len = strlen(search_bar->text);
        size_t clipLen = strlen(clip);
        size_t cursor = (size_t)search_bar->cursor;
        if (cursor > len)
            cursor = len;
        char *txt = DBJ_MALLOC(len + clipLen + 1);
        if (txt)
        {
            memcpy(txt, search_bar->text, cursor);
            memcpy(txt + cursor, clip, clipLen);
            memcpy(txt + cursor + clipLen, search_bar->text + cursor, len - cursor + 1);
            DBJ_FREE(search_bar->text);
            search_bar->text = txt;
            search_bar->cursor = (int)(cursor + clipLen);
            update_address_texture();
        }
    }
}

static void address_bar_undo(void)
{
    if (address_undo_text)
    {
        search_bar_t *search_bar = search_bar_instance();
        char *previous = DBJ_STRDUP(search_bar->text ? search_bar->text : "");
        DBJ_FREE(search_bar->text);
        search_bar->text = address_undo_text;
        address_undo_text = previous;
        search_bar->selected = false;
        search_bar->cursor = (int)strlen(search_bar->text);
        update_address_texture();
    }
}

static void copy_parsed_html(void);
static void close_context_menu(void);

static void key_down(SDL_Event event, bool *running)
{
    SDL_KeyCode key = event.key.keysym.sym;

    if (pendingExitConfirm)
    {
        if (key == SDLK_y)
        {
            pendingExitConfirm = false;
            set_status_prompt(nullptr);
            *running = false;
        }
        else if (key == SDLK_n || key == SDLK_ESCAPE)
        {
            pendingExitConfirm = false;
            set_status_prompt(nullptr);
        }
        return;
    }

    tab_bar_t *bar = tab_bar_instance();
    search_bar_t *search_bar = search_bar_instance();
    if ((event.key.keysym.mod & KMOD_CTRL) &&
        (event.key.keysym.mod & KMOD_SHIFT) &&
        key == SDLK_c)
    {
        copy_parsed_html();
    }

    if (search_bar->r1)
    {
        if (event.key.keysym.scancode == SDL_SCANCODE_BACKSPACE)
        {
            push_address_undo();
            if (search_bar->selected)
            {
                clear_search_bar_text();
            }
            else
            {
                size_t len = strlen(search_bar->text);
                size_t cursor = (size_t)search_bar->cursor;
                if (cursor > len)
                    cursor = len;

                if (cursor > 0)
                {
                    size_t deleteFrom = utf8_prev_boundary(search_bar->text, cursor);
                    if (event.key.keysym.mod & KMOD_CTRL)
                    {
                        while (deleteFrom > 0 && search_bar->text[deleteFrom - 1] != ' ')
                            deleteFrom = utf8_prev_boundary(search_bar->text, deleteFrom);
                    }

                    size_t tailLen = len - cursor;
                    memmove(search_bar->text + deleteFrom, search_bar->text + cursor, tailLen + 1);
                    search_bar->cursor = (int)deleteFrom;

                    if (deleteFrom + tailLen == 0)
                    {
                        SDL_DestroyTexture(search_bar->t2);
                        search_bar->t2 = 0;
                        search_bar->tw = 0;
                        search_bar->selectedSuggestion = -1;
                    }
                    else
                    {
                        update_address_texture();
                    }
                }
            }
        }

        if (key == SDLK_LEFT)
        {
            if (search_bar->selected)
            {
                search_bar->selected = false;
                search_bar->cursor = 0;
            }
            else
            {
                search_bar->cursor = (int)utf8_prev_boundary(search_bar->text, (size_t)search_bar->cursor);
            }
        }
        else if (key == SDLK_RIGHT)
        {
            if (search_bar->selected)
            {
                search_bar->selected = false;
                search_bar->cursor = (int)strlen(search_bar->text);
            }
            else
            {
                search_bar->cursor = (int)utf8_next_boundary(search_bar->text, (size_t)search_bar->cursor);
            }
        }
        else if (key == SDLK_HOME)
        {
            search_bar->selected = false;
            search_bar->cursor = 0;
        }
        else if (key == SDLK_END)
        {
            search_bar->selected = false;
            search_bar->cursor = (int)strlen(search_bar->text);
        }

        if (search_bar->showSuggestions && (key == SDLK_DOWN || key == SDLK_UP))
        {
            size_t count = suggestion_count();
            if (count > 0)
            {
                if (key == SDLK_DOWN)
                {
                    if (search_bar->selectedSuggestion + 1 < (int)count)
                        search_bar->selectedSuggestion++;
                }
                else if (search_bar->selectedSuggestion > -1)
                {
                    search_bar->selectedSuggestion--;
                }
            }
        }

        if (key == SDLK_RETURN && search_bar->text && tab_bar_current(bar))
        {
            char *url = search_bar->selectedSuggestion >= 0 ? suggestion_text_at(search_bar->selectedSuggestion) : nullptr;
            if (!url)
                url = resolve_address_bar_input(search_bar->text);
            if (url)
                navigate_tab(tab_bar_current(bar), url);
        }

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_a)
            address_bar_select_all();

        if ((event.key.keysym.mod & KMOD_CTRL) && !(event.key.keysym.mod & KMOD_SHIFT) &&
            key == SDLK_c)
            address_bar_copy();

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_x)
            address_bar_cut();

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_v)
            address_bar_paste();

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_z)
            address_bar_undo();
    }

    if (key == SDLK_ESCAPE)
    {
        search_bar->r1 = false;
        search_bar->selected = false;
        search_bar->showSuggestions = false;
        search_bar->selectedSuggestion = -1;
        SHOW_SETTINGS_MENU = false;
        close_context_menu();
        if (page_view_tool_instance()->active)
        {
            tab_t *currentTab = tab_bar_current(bar);
            page_view_toggle(currentTab ? page_of(currentTab) : nullptr);
        }
    }

    if ((event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_o)
    {
        search_bar->r1 = true;
    }

    if ((event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_t)
    {
        tab_ptr_result_t added = tab_bar_add(bar, "New Tab", "");
        if (DBJ_RESULT_IS_ERR(added))
            DBJ_WARN_LOG("tab_bar_add: %s", added.err.message);
    }

    if (key == SDLK_F1)
    {
        tab_ptr_result_t added = tab_bar_add(bar, "Help", "");
        if (DBJ_RESULT_IS_ERR(added))
            DBJ_WARN_LOG("tab_bar_add: %s", added.err.message);
        else
            navigate_tab(added.ok.my_value, DBJ_STRDUP(HELP_PAGE_URL));
    }

    if ((event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_w)
    {
        tab_bar_close(bar, tab_bar_current(bar));
        if (!tab_bar_current(bar))
            *running = false;
    }

    if (tab_bar_first(bar) && (event.key.keysym.mod & KMOD_CTRL) &&
        key >= SDLK_1 && key < SDLK_9)
    {
        int tab = key - SDLK_1;
        tab_t *node = tab_bar_first(bar);
        int i = 0;
        for (; i < tab; i++)
        {
            tab_t *advanced = tab_bar_next(bar, node);
            if (!advanced)
                break;
            node = advanced;
        }
        tab_bar_set_current(bar, node);
    }

    if (tab_bar_first(bar) && (event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_9)
    {
        tab_bar_set_current(bar, tab_bar_last(bar));
    }

    if (tab_bar_first(bar) && (event.key.keysym.mod & KMOD_CTRL) && (event.key.keysym.mod & KMOD_SHIFT) &&
        key == SDLK_TAB)
    {
        tab_t *previous = tab_bar_prev(bar, tab_bar_current(bar));
        tab_bar_set_current(bar, previous ? previous : tab_bar_last(bar));
    }
    else if (tab_bar_first(bar) && (event.key.keysym.mod & KMOD_CTRL) &&
             key == SDLK_TAB)
    {
        tab_t *advanced = tab_bar_next(bar, tab_bar_current(bar));
        tab_bar_set_current(bar, advanced ? advanced : tab_bar_first(bar));
    }
}

static void open_help(void)
{
    tab_ptr_result_t added = tab_bar_add(tab_bar_instance(), "Help", "");
    if (DBJ_RESULT_IS_ERR(added))
    {
        DBJ_WARN_LOG("tab_bar_add: %s", added.err.message);
        return;
    }
    navigate_tab(added.ok.my_value, DBJ_STRDUP(HELP_PAGE_URL));
}

static void print_history(void)
{
    tab_t *tab = tab_bar_current(tab_bar_instance());
    if (!tab)
        return;
    DBJ_LOG("History for current tab:");
    for (int k = 0; k < tab->backCount; k++)
        DBJ_LOG("  %s", tab->backStack[k]);
    DBJ_LOG("  %s (current)", tab->src);
    for (int k = tab->forwardCount - 1; k >= 0; k--)
        DBJ_LOG("  %s", tab->forwardStack[k]);
}

static void copy_parsed_html(void)
{
    tab_t *tab = tab_bar_current(tab_bar_instance());
    if (!tab || tab->pageState != PAGE_READY)
    {
        DBJ_WARN_LOG("Cannot copy parsed HTML: no page is ready");
        return;
    }
    const page_t *page = page_of(tab); /* non-nullptr: PAGE_READY only once a page exists */
    serialized_html_ptr_result htmlResult = page->serialize(page);
    if (DBJ_RESULT_IS_FATAL(htmlResult))
    {
        DBJ_FATAL_LOG("Out of memory: failed to serialize parsed HTML: %s", htmlResult.err.message);
        exit(1);
    }
    if (DBJ_RESULT_IS_ERR(htmlResult))
    {
        DBJ_ERR_LOG("Failed to serialize parsed HTML: %s", htmlResult.err.message);
        return;
    }
    char *html = htmlResult.ok.my_value;
    defer { DBJ_FREE(html); }
    if (SDL_SetClipboardText(html) < 0)
        DBJ_ERR_LOG("Failed to copy parsed HTML: %s", SDL_GetError());
}

/* Right-click context menus: one shared renderer/hit-test for a small
   list of text rows, fed by whichever "open" function matches where
   the right-click landed (address bar vs. page content). */
typedef enum : unsigned char
{
    CONTEXT_MENU_NONE,
    CONTEXT_MENU_ADDRESS,
    CONTEXT_MENU_PAGE
} context_menu_kind_t;

typedef enum : unsigned char
{
    CTX_ACTION_NONE,
    CTX_CUT,
    CTX_COPY,
    CTX_PASTE,
    CTX_SELECT_ALL,
    CTX_BACK,
    CTX_FORWARD,
    CTX_RELOAD,
    CTX_COPY_LINK,
    CTX_PAGE_VIEW,
    CTX_SAVE_PAGE_VIEW_AS
} context_menu_action;

#define MAX_CONTEXT_MENU_ITEMS 7
#define CONTEXT_MENU_WIDTH 170
#define CONTEXT_MENU_ROW_HEIGHT 32

static context_menu_kind_t context_menu_kind = CONTEXT_MENU_NONE;
static int context_menu_x = 0;
static int context_menu_y = 0;
static int context_menu_hovered_row = -1;
static int context_menu_item_count = 0;
static const char *context_menu_labels[MAX_CONTEXT_MENU_ITEMS];
static context_menu_action context_menu_actions[MAX_CONTEXT_MENU_ITEMS];
static SDL_Texture *context_menu_textures[MAX_CONTEXT_MENU_ITEMS];
static char *context_menu_link_href = nullptr;

static void close_context_menu(void)
{
    context_menu_kind = CONTEXT_MENU_NONE;
    context_menu_hovered_row = -1;
    DBJ_FREE(context_menu_link_href);
    context_menu_link_href = nullptr;
}

[[nodiscard]] static SDL_Rect context_menu_rect(void)
{
    int height = context_menu_item_count * CONTEXT_MENU_ROW_HEIGHT;
    int x = context_menu_x;
    int y = context_menu_y;
    if (x + CONTEXT_MENU_WIDTH > WINDOW_W)
        x = WINDOW_W - CONTEXT_MENU_WIDTH;
    if (y + height > WINDOW_H)
        y = WINDOW_H - height;
    return (SDL_Rect){x, y, CONTEXT_MENU_WIDTH, height};
}

static void rebuild_context_menu_textures(void)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

    for (int row = 0; row < MAX_CONTEXT_MENU_ITEMS; row++)
    {
        SDL_DestroyTexture(context_menu_textures[row]);
        context_menu_textures[row] = nullptr;
    }
    for (int row = 0; row < context_menu_item_count; row++)
    {
        dbj_ttf_lock();
        SDL_Surface *surface = TTF_RenderUTF8_Blended(chrome_font_regular, context_menu_labels[row],
                                                      (SDL_Color){225, 225, 225, 255});
        dbj_ttf_unlock();
        if (!surface)
            continue;
        defer { SDL_FreeSurface(surface); }
        context_menu_textures[row] = SDL_CreateTextureFromSurface(renderer, surface);
    }
}

static void open_address_context_menu(int x, int y)
{
    context_menu_kind = CONTEXT_MENU_ADDRESS;
    context_menu_x = x;
    context_menu_y = y;
    context_menu_hovered_row = -1;

    int row = 0;
    context_menu_labels[row] = "Cut";
    context_menu_actions[row++] = CTX_CUT;
    context_menu_labels[row] = "Copy";
    context_menu_actions[row++] = CTX_COPY;
    context_menu_labels[row] = "Paste";
    context_menu_actions[row++] = CTX_PASTE;
    context_menu_labels[row] = "Select All";
    context_menu_actions[row++] = CTX_SELECT_ALL;
    context_menu_item_count = row;
    rebuild_context_menu_textures();

    search_bar_instance()->r1 = true;
}

/* tag's "href" attribute, as a fresh NUL-terminated copy for resolve_url() --
   dom_attr's value is a slice into the page source, never NUL-terminated.
   nullptr if tag is not an <a> or has no "href". Caller DBJ_FREE()s the result. */
[[nodiscard]] static char *href_attr_copy(const dom_node *tag)
{
    if (!tag)
        return nullptr;
    const dom_attr *href = dom_attr_find(tag->element.attrs, "href");
    if (!href)
        return nullptr;
    size_t len = slice_len(href->value);
    char *copy = DBJ_MALLOC(len + 1);
    if (!copy)
        return nullptr;
    memcpy(copy, slice_ptr(href->value), len);
    copy[len] = '\0';
    return copy;
}

static void open_page_context_menu(int x, int y)
{
    context_menu_kind = CONTEXT_MENU_PAGE;
    context_menu_x = x;
    context_menu_y = y;
    context_menu_hovered_row = -1;

    DBJ_FREE(context_menu_link_href);
    context_menu_link_href = nullptr;
    tab_t *tab = tab_bar_current(tab_bar_instance());
    const page_t *page = tab ? page_of(tab) : nullptr;
    char *href = page ? href_attr_copy(page->hoveredLink) : nullptr;
    defer { DBJ_FREE(href); }
    if (href)
    {
        ResolvedUrlPtrResult resolved = resolve_url(tab->src, href);
        if (DBJ_RESULT_IS_FATAL(resolved))
        {
            DBJ_FATAL_LOG("Out of memory: open_page_context_menu: resolve_url failed: %s", resolved.err.message);
            exit(1);
        }
        if (DBJ_RESULT_IS_OK(resolved))
            context_menu_link_href = resolved.ok.my_value;
        else
            DBJ_WARN_LOG("open_page_context_menu: resolve_url failed: %s", resolved.err.message);
    }

    int row = 0;
    context_menu_labels[row] = "Back";
    context_menu_actions[row++] = CTX_BACK;
    context_menu_labels[row] = "Forward";
    context_menu_actions[row++] = CTX_FORWARD;
    context_menu_labels[row] = "Reload";
    context_menu_actions[row++] = CTX_RELOAD;
    if (context_menu_link_href)
    {
        context_menu_labels[row] = "Copy Link";
        context_menu_actions[row++] = CTX_COPY_LINK;
    }
    /* Nothing to scale down on the empty-tab splash (render_page(), src/renderer/page.c, uses
       this same tab->src check to tell it apart from a real page). */
    if (tab && tab->src && tab->src[0])
    {
        context_menu_labels[row] = page_view_tool_instance()->active ? "Normal View" : "Page View";
        context_menu_actions[row++] = CTX_PAGE_VIEW;
        if (page_view_tool_instance()->active)
        {
            context_menu_labels[row] = "Save Page View As...";
            context_menu_actions[row++] = CTX_SAVE_PAGE_VIEW_AS;
        }
    }
    context_menu_item_count = row;
    rebuild_context_menu_textures();
}

static void activate_context_menu_row(int row)
{
    if (row < 0 || row >= context_menu_item_count)
        return;

    switch (context_menu_actions[row])
    {
    case CTX_ACTION_NONE:
        break;
    case CTX_CUT:
        address_bar_cut();
        break;
    case CTX_COPY:
        address_bar_copy();
        break;
    case CTX_PASTE:
        address_bar_paste();
        break;
    case CTX_SELECT_ALL:
        address_bar_select_all();
        break;
    case CTX_BACK:
        go_back_tab(tab_bar_current(tab_bar_instance()));
        break;
    case CTX_FORWARD:
        go_forward_tab(tab_bar_current(tab_bar_instance()));
        break;
    case CTX_RELOAD:
        reload_tab(tab_bar_current(tab_bar_instance()));
        break;
    case CTX_COPY_LINK:
        if (context_menu_link_href)
            SDL_SetClipboardText(context_menu_link_href);
        break;
    case CTX_PAGE_VIEW:
    {
        tab_t *tab = tab_bar_current(tab_bar_instance());
        page_view_toggle(tab ? page_of(tab) : nullptr);
        break;
    }
    case CTX_SAVE_PAGE_VIEW_AS:
    {
        tab_t *tab = tab_bar_current(tab_bar_instance());
        page_view_save_as(tab ? page_of(tab) : nullptr);
        break;
    }
    }
}

void draw_context_menu(void)
{
    if (context_menu_kind == CONTEXT_MENU_NONE)
        return;

    SDL_Renderer *renderer = renderer_instance()->renderer;

    SDL_Rect menu = context_menu_rect();

    roundedBoxRGBA(renderer, menu.x, menu.y, menu.x + menu.w, menu.y + menu.h, 6,
                   MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);
    roundedRectangleRGBA(renderer, menu.x, menu.y, menu.x + menu.w, menu.y + menu.h, 6,
                         ACCENT_COLOR.r, ACCENT_COLOR.g, ACCENT_COLOR.b, ACCENT_COLOR.a);

    for (int row = 0; row < context_menu_item_count; row++)
    {
        SDL_Rect rowRect = {menu.x + 2, menu.y + row * CONTEXT_MENU_ROW_HEIGHT, menu.w - 4, CONTEXT_MENU_ROW_HEIGHT};
        if (row == context_menu_hovered_row)
        {
            SDL_SetRenderDrawColor(renderer, 71, 71, 71, 255);
            SDL_RenderFillRect(renderer, &rowRect);
        }

        if (!context_menu_textures[row])
            continue;
        int textWidth, textHeight;
        SDL_QueryTexture(context_menu_textures[row], nullptr, nullptr, &textWidth, &textHeight);
        SDL_Rect textRect = {
            rowRect.x + BORDER_PADDING * 2,
            rowRect.y + (CONTEXT_MENU_ROW_HEIGHT - textHeight) / 2,
            textWidth,
            textHeight};
        SDL_RenderCopy(renderer, context_menu_textures[row], nullptr, &textRect);
    }
}

static void empty_cache(void)
{
    switch (network_empty_cache())
    {
    case CACHE_EMPTIED:
        show_status_notice("The cache is empty now", false);
        break;
    case CACHE_NOT_IN_USE:
        show_status_notice("The cache is not in use", false);
        break;
    case CACHE_NOT_EMPTIED:
        DBJ_ERR_LOG("empty_cache: some copies could not be removed");
        show_status_notice("The cache could not be emptied", true);
        break;
    }
}

/* Puts up a persistent status bar prompt instead of exiting outright -- key_down()'s own
   pendingExitConfirm check resolves it on the next y/n/Escape keypress. set_status_prompt,
   not set_status_message: the latter's segment is update_tab_loads()'s own (src/browser/
   tabs.c), rewritten on every frame, so the question would vanish again as soon as the
   next draw_frame() ran -- often within the very same event, before it was ever seen. */
static void ask_exit_confirmation(void)
{
    pendingExitConfirm = true;
    set_status_prompt("Exit speculator? (y/n)");
}

[[nodiscard]] static bool handle_settings_menu_click(int x, int y, bool *running)
{
    if (!SHOW_SETTINGS_MENU)
        return false;

    SDL_Rect menu = settings_menu_rect();
    if (x < menu.x || x >= menu.x + menu.w || y < menu.y || y >= menu.y + menu.h)
    {
        SHOW_SETTINGS_MENU = false;
        return true;
    }

    int rowHeight = settings_row_height();
    int row = rowHeight ? (y - menu.y) / rowHeight : -1;
    SHOW_SETTINGS_MENU = false;

    switch (row)
    {
    case 0:
    {
        tab_ptr_result_t added = tab_bar_add(tab_bar_instance(), "New Tab", "");
        if (DBJ_RESULT_IS_ERR(added))
            DBJ_WARN_LOG("tab_bar_add: %s", added.err.message);
        break;
    }
    case 1:
        print_history();
        break;
    case 2:
        open_help();
        break;
    case 3:
        dbj_config_load();
        show_status_notice("speculator.ini reloaded", false);
        break;
    case 4:
        empty_cache();
        break;
    case 5:
        ask_exit_confirmation();
        break;
    default:
        break;
    }
    return true;
}

static void mouse_down(SDL_Event event, bool *running)
{
    int x = event.motion.x, y = event.motion.y;
    tab_bar_t *bar = tab_bar_instance();
    search_bar_t *search_bar = search_bar_instance();

    if (event.button.button == SDL_BUTTON_RIGHT)
    {
        SDL_Rect addressRect = address_bar_rect();
        if (y > BORDER_HEIGHT && y < 2 * BORDER_HEIGHT &&
            x > addressRect.x && x < addressRect.x + addressRect.w &&
            y > addressRect.y && y < addressRect.y + addressRect.h)
            open_address_context_menu(x, y);
        else if (tab_bar_current(bar) && y > 2 * BORDER_HEIGHT)
            open_page_context_menu(x, y);
        else
            close_context_menu();
        return;
    }

    if (context_menu_kind != CONTEXT_MENU_NONE)
    {
        SDL_Rect menu = context_menu_rect();
        if (x >= menu.x && x < menu.x + menu.w && y >= menu.y && y < menu.y + menu.h)
            activate_context_menu_row((y - menu.y) / CONTEXT_MENU_ROW_HEIGHT);
        close_context_menu();
        return;
    }

    is_mouse_down = true;

    if (handle_settings_menu_click(x, y, running))
        return;

    char *suggestion = suggestion_at(x, y);
    if (suggestion)
    {
        tab_t *tab = tab_bar_current(bar);
        defer { if (!tab) DBJ_FREE(suggestion); }
        if (tab)
            navigate_tab(tab, suggestion);
        search_bar->showSuggestions = false;
        search_bar->selectedSuggestion = -1;
        return;
    }

    tab_t *tab = tab_bar_current(bar);
    const page_t *page = tab ? page_of(tab) : nullptr;
    SDL_Rect scrollThumb;
    if (page && page->scrollbar_rect(page, &scrollThumb) &&
        x >= scrollThumb.x && x < scrollThumb.x + scrollThumb.w &&
        y >= scrollThumb.y && y < scrollThumb.y + scrollThumb.h)
    {
        dragging_scrollbar = true;
        drag_start_mouse_y = y;
        drag_start_scroll_y = page->scrollY;
        return;
    }

    if (y > BORDER_HEIGHT && y < 2 * BORDER_HEIGHT)
    {
        SDL_Rect addressRect = address_bar_rect();
        if (x > addressRect.x && x < addressRect.x + addressRect.w && y > addressRect.y && y < addressRect.y + addressRect.h)
        {
            if (!search_bar->r1 && search_bar->text[0])
            {
                search_bar->selected = true;
                search_bar->cursor = (int)strlen(search_bar->text);
            }
            else
            {
                search_bar->selected = false;
                search_bar->cursor = address_cursor_from_x(search_bar->text, x);
            }
            search_bar->r1 = true;
        }
        else
        {
            search_bar->r1 = false;
            search_bar->selected = false;
            search_bar->showSuggestions = false;
            search_bar->selectedSuggestion = -1;
        }

        SDL_Rect backRect = {2 * BORDER_PADDING, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect forwardRect = {5 * BORDER_PADDING + BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect reloadRect = {8 * BORDER_PADDING + 2 * BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect homeRect = {11 * BORDER_PADDING + 3 * BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect starRect = {WINDOW_W - (7 * BORDER_PADDING + 2 * BORDER_ICON_H), 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};

        if (x > backRect.x && x < backRect.x + backRect.w && y > backRect.y && y < backRect.y + backRect.h)
        {
            go_back_tab(tab_bar_current(bar));
        }
        else if (x > forwardRect.x && x < forwardRect.x + forwardRect.w && y > forwardRect.y && y < forwardRect.y + forwardRect.h)
        {
            go_forward_tab(tab_bar_current(bar));
        }
        else if (x > reloadRect.x && x < reloadRect.x + reloadRect.w && y > reloadRect.y && y < reloadRect.y + reloadRect.h)
        {
            reload_tab(tab_bar_current(bar));
        }
        else if (tab_bar_current(bar) && dbj_config.home_url[0] && x > homeRect.x && x < homeRect.x + homeRect.w && y > homeRect.y && y < homeRect.y + homeRect.h)
        {
            char *url = DBJ_STRDUP(dbj_config.home_url);
            if (url)
                navigate_tab(tab_bar_current(bar), url);
        }
        else if (tab_bar_current(bar) && x > starRect.x && x < starRect.x + starRect.w && y > starRect.y && y < starRect.y + starRect.h)
        {
            tab_bar_current(bar)->bookmarked = !tab_bar_current(bar)->bookmarked;
        }
    }
    else
    {
        search_bar->r1 = false;
        search_bar->selected = false;
        search_bar->showSuggestions = false;
        search_bar->selectedSuggestion = -1;
    }

    if (y < BORDER_HEIGHT)
    {
        SDL_Rect menuRect = {
            (MENU_BUTTON_WIDTH - BORDER_ICON_H) / 2,
            BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
            BORDER_ICON_H,
            BORDER_ICON_H};
        if (x > menuRect.x && x < menuRect.x + menuRect.w && y > menuRect.y && y < menuRect.y + menuRect.h)
        {
            SHOW_SETTINGS_MENU = !SHOW_SETTINGS_MENU;
        }
    }

    if (y < BORDER_HEIGHT + 50)
    {
        int tabX = MENU_BUTTON_WIDTH + 2 * BORDER_PADDING - tab_offset;
        tab_t *ptr = tab_bar_first(bar);
        while (ptr != nullptr)
        {
            tab_t *next = tab_bar_next(bar, ptr);
            int tabW = tab_width(ptr);

            int closeCenterX = tabX + tabW - 2 * BORDER_PADDING - BORDER_ICON_H / 2;
            int dx = x - closeCenterX;
            int dy = y - BORDER_HEIGHT / 2;

            if (dx * dx + dy * dy <= (BORDER_ICON_H) * (BORDER_ICON_H))
            {
                tab_bar_close(bar, ptr);
            }
            else if (x > tabX && x < tabX + tabW && y > BORDER_PADDING * 1.3 && y < BORDER_HEIGHT - BORDER_PADDING)
            {
                tab_bar_set_current(bar, ptr);
            }

            tabX += tabW + 2 * BORDER_PADDING;
            ptr = next;
        }
    }

    if (x > WINDOW_W - 200 && y < 100)
    {
        SDL_Rect r1 = {
            WINDOW_W - BORDER_PADDING * 6 - 3 * BORDER_ICON_H + BORDER_ICON_H / 2,
            BORDER_HEIGHT / 2,
            BORDER_ICON_H,
            BORDER_ICON_H};
        SDL_Rect r2 = {
            WINDOW_W - BORDER_PADDING * 4 - 2 * BORDER_ICON_H + BORDER_ICON_H / 2,
            BORDER_HEIGHT / 2,
            BORDER_ICON_H,
            BORDER_ICON_H};

        if ((x - r1.x) * (x - r1.x) + (y - r1.y) * (y - r1.y) <= (BORDER_ICON_H / 2 + 5) * (BORDER_ICON_H / 2 + 5))
        {
            tab_offset -= TAB_WIDTH;
            if (tab_offset < 0)
                tab_offset = 0;
        }
        else if ((x - r2.x) * (x - r2.x) + (y - r2.y) * (y - r2.y) <= (BORDER_ICON_H / 2 + 5) * (BORDER_ICON_H / 2 + 5))
        {
            tab_offset += TAB_WIDTH;
        }
    }

    if (y > 2 * BORDER_HEIGHT)
    {
        /* looked up again, not the one above: a click in the chrome may have switched tabs */
        tab_t *tab = tab_bar_current(bar);
        page_t *clicked = tab ? page_of(tab) : nullptr;
        if (clicked && clicked->hoveredLink)
        {
            char *href = href_attr_copy(clicked->hoveredLink);
            defer { DBJ_FREE(href); }
            if (href)
            {
                char *url = nullptr;
                ResolvedUrlPtrResult resolved = resolve_url(tab->src, href);
                if (DBJ_RESULT_IS_FATAL(resolved))
                {
                    DBJ_FATAL_LOG("Out of memory: mouse_down: resolve_url failed: %s", resolved.err.message);
                    exit(1);
                }
                if (DBJ_RESULT_IS_OK(resolved))
                    url = resolved.ok.my_value;
                else
                    DBJ_WARN_LOG("mouse_down: resolve_url failed: %s", resolved.err.message);

                if (url)
                {
                    DBJ_LOG("navigating to %s", url);
                    navigate_tab(tab, url);
                }
            }
        }
        else if (clicked && clicked->hoveredDetails)
            clicked->toggle_details(clicked, clicked->hoveredDetails);
    }
}

static void mouse_motion(SDL_Event event)
{
    int x = event.motion.x, y = event.motion.y;
    mouse_x = x;
    mouse_y = y;

    tab_t *tab = tab_bar_current(tab_bar_instance());
    page_t *page = tab ? page_of(tab) : nullptr;
    if (dragging_scrollbar && page)
    {
        SDL_Rect thumb;
        if (page->scrollbar_rect(page, &thumb))
        {
            int viewHeight = WINDOW_H - 2 * BORDER_HEIGHT;
            int trackRange = viewHeight - thumb.h;
            int scrollRange = page->MAXHEIGHT - viewHeight;
            if (trackRange > 0 && scrollRange > 0)
            {
                int deltaY = y - drag_start_mouse_y;
                int newScrollY = drag_start_scroll_y + (int)((double)deltaY / trackRange * scrollRange);
                if (newScrollY < 0)
                    newScrollY = 0;
                if (newScrollY > scrollRange)
                    newScrollY = scrollRange;
                page->scrollY = newScrollY;
            }
        }
        return;
    }

    if (y < BORDER_HEIGHT)
    {
        SDL_Rect menuRect = {
            (MENU_BUTTON_WIDTH - BORDER_ICON_H) / 2,
            BORDER_HEIGHT / 2 - BORDER_ICON_H / 2,
            BORDER_ICON_H,
            BORDER_ICON_H};
        border_icons.r8 = (x > menuRect.x && x < menuRect.x + menuRect.w && y > menuRect.y && y < menuRect.y + menuRect.h);
    }
    else
    {
        border_icons.r8 = false;
    }

    if (SHOW_SETTINGS_MENU)
    {
        SDL_Rect menu = settings_menu_rect();
        int rowHeight = settings_row_height();
        if (rowHeight && x >= menu.x && x < menu.x + menu.w && y >= menu.y && y < menu.y + menu.h)
            hoveredSettingsRow = (y - menu.y) / rowHeight;
        else
            hoveredSettingsRow = -1;
    }
    else
    {
        hoveredSettingsRow = -1;
    }

    if (context_menu_kind != CONTEXT_MENU_NONE)
    {
        SDL_Rect menu = context_menu_rect();
        if (x >= menu.x && x < menu.x + menu.w && y >= menu.y && y < menu.y + menu.h)
            context_menu_hovered_row = (y - menu.y) / CONTEXT_MENU_ROW_HEIGHT;
        else
            context_menu_hovered_row = -1;
    }

    if (y > BORDER_HEIGHT && y < 2 * BORDER_HEIGHT)
    {
        SDL_Rect backRect = {2 * BORDER_PADDING, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect forwardRect = {5 * BORDER_PADDING + BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect reloadRect = {8 * BORDER_PADDING + 2 * BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect homeRect = {11 * BORDER_PADDING + 3 * BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect starRect = {WINDOW_W - (7 * BORDER_PADDING + 2 * BORDER_ICON_H), 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};

        search_icons.r1 = (x > backRect.x && x < backRect.x + backRect.w && y > backRect.y && y < backRect.y + backRect.h);
        search_icons.r2 = (x > forwardRect.x && x < forwardRect.x + forwardRect.w && y > forwardRect.y && y < forwardRect.y + forwardRect.h);
        search_icons.r3 = (x > reloadRect.x && x < reloadRect.x + reloadRect.w && y > reloadRect.y && y < reloadRect.y + reloadRect.h);
        search_icons.r9 = (x > homeRect.x && x < homeRect.x + homeRect.w && y > homeRect.y && y < homeRect.y + homeRect.h);
        search_icons.r4 = (x > starRect.x && x < starRect.x + starRect.w && y > starRect.y && y < starRect.y + starRect.h);
    }
    else
    {
        search_icons.r1 = search_icons.r2 = search_icons.r3 = search_icons.r4 = search_icons.r9 = false;
    }

    hovered_close_tab = nullptr;
    if (y < BORDER_HEIGHT + 50)
    {
        int tabX = MENU_BUTTON_WIDTH + 2 * BORDER_PADDING - tab_offset;
        tab_bar_t *bar = tab_bar_instance();
        for (tab_t *ptr = tab_bar_first(bar); ptr; ptr = tab_bar_next(bar, ptr))
        {
            int tabW = tab_width(ptr);
            int closeCenterX = tabX + tabW - 2 * BORDER_PADDING - BORDER_ICON_H / 2;
            int dx = x - closeCenterX;
            int dy = y - BORDER_HEIGHT / 2;

            if (dx * dx + dy * dy <= (BORDER_ICON_H) * (BORDER_ICON_H))
            {
                hovered_close_tab = ptr;
                break;
            }

            tabX += tabW + 2 * BORDER_PADDING;
        }
    }

    if (x > WINDOW_W - 200 && y < 100)
    {
        SDL_Rect r1 = {
            WINDOW_W - BORDER_PADDING * 6 - 3 * BORDER_ICON_H + BORDER_ICON_H / 2,
            BORDER_HEIGHT / 2,
            BORDER_ICON_H,
            BORDER_ICON_H};
        SDL_Rect r2 = {
            WINDOW_W - BORDER_PADDING * 4 - 2 * BORDER_ICON_H + BORDER_ICON_H / 2,
            BORDER_HEIGHT / 2,
            BORDER_ICON_H,
            BORDER_ICON_H};

        if ((x - r1.x) * (x - r1.x) + (y - r1.y) * (y - r1.y) <= (BORDER_ICON_H / 2 + 5) * (BORDER_ICON_H / 2 + 5))
        {
            border_icons.r2 = true;
        }
        else
        {
            border_icons.r2 = false;
        }

        if ((x - r2.x) * (x - r2.x) + (y - r2.y) * (y - r2.y) <= (BORDER_ICON_H / 2 + 5) * (BORDER_ICON_H / 2 + 5))
        {
            border_icons.r4 = true;
        }
        else
        {
            border_icons.r4 = false;
        }
    }
}

void handle_event(SDL_Event event, bool *running)
{
    SDL_GetMouseState(&mouse_x, &mouse_y);
    mouse_initialized = true;

    switch (event.type)
    {
    case SDL_MOUSEWHEEL:
        wheel(event, mouse_y);
        break;
    case SDL_TEXTINPUT:
        text_input(event);
        break;
    case SDL_KEYDOWN:
        key_down(event, running);
        break;
    case SDL_MOUSEBUTTONDOWN:
        mouse_down(event, running);
        break;
    case SDL_MOUSEBUTTONUP:
        is_mouse_down = false;
        dragging_scrollbar = false;
        break;
    case SDL_MOUSEMOTION:
        mouse_motion(event);
        break;
    case SDL_WINDOWEVENT:
        if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
            event.window.event == SDL_WINDOWEVENT_MAXIMIZED ||
            event.window.event == SDL_WINDOWEVENT_RESTORED)
        {
            update_window_size(); /* the next draw_frame() re-fits the current page, before it draws */
        }
        break;
    }
}
