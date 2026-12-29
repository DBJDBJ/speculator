#include "browser/events.h"
#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "browser/tabs.h"
#include "browser/address_resolve.h"
#include "html/parser.h"
#include "html/dom_node.h"
#include "network/network.h"
#include "utils/mouse.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

static int draggingScrollbar = 0;
static int dragStartMouseY = 0;
static int dragStartScrollY = 0;

/* One-level undo for the address bar: holds the text as it was just
   before the edit in progress, so Ctrl+Z can swap it back in (and,
   pressed again, swap forward -- a toggle rather than a full stack). */
static char *addressUndoText = nullptr;

/* search_bar.cursor is a byte offset; these step it a whole UTF-8
   codepoint at a time so Left/Right/Backspace never land inside a
   multi-byte character. */
static size_t utf8PrevBoundary(const char *text, size_t pos)
{
    if (pos == 0)
        return 0;
    pos--;
    while (pos > 0 && (text[pos] & 0xC0) == 0x80)
        pos--;
    return pos;
}

static size_t utf8NextBoundary(const char *text, size_t pos)
{
    size_t len = strlen(text);
    if (pos >= len)
        return len;
    pos++;
    while (pos < len && (text[pos] & 0xC0) == 0x80)
        pos++;
    return pos;
}

static void pushAddressUndo(void)
{
    char *copy = DBJ_STRDUP(search_bar.text ? search_bar.text : "");
    if (!copy)
        return;
    DBJ_FREE(addressUndoText);
    addressUndoText = copy;
}

static void updateAddressTexture(void)
{
    if (search_bar.text[0] == '\0')
    {
        SDL_DestroyTexture(search_bar.t2);
        search_bar.t2 = nullptr;
        search_bar.tw = 0;
        search_bar.th = search_bar.dth;
        SHOW_SEARCH_SUGGESTION = true;
        selectedSuggestion = -1;
        return;
    }

    dbj_ttf_lock();
    SDL_Surface *surface = TTF_RenderUTF8_Blended(poppins_regular, search_bar.text,
                                                  (SDL_Color){205, 205, 205, 255});
    dbj_ttf_unlock();
    if (!surface)
        return;
    defer { SDL_FreeSurface(surface); }

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroyTexture(search_bar.t2);
    search_bar.t2 = texture;
    search_bar.tw = surface->w;
    search_bar.th = surface->h;
    SHOW_SEARCH_SUGGESTION = true;
    selectedSuggestion = -1;
}

static Tab *lastSyncedTab = nullptr;
static const char *lastSyncedSrc = nullptr;

void syncAddressBarText(void)
{
    if (!currentTab)
        return;

    if (currentTab == lastSyncedTab && currentTab->src == lastSyncedSrc)
        return;

    char *copy = DBJ_STRDUP(currentTab->src ? currentTab->src : "");
    if (!copy)
        return;

    lastSyncedTab = currentTab;
    lastSyncedSrc = currentTab->src;

    DBJ_FREE(search_bar.text);
    search_bar.text = copy;
    search_bar.r1 = false;
    search_bar.selected = false;
    search_bar.cursor = (int)strlen(copy);
    updateAddressTexture();
    SHOW_SEARCH_SUGGESTION = false;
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

        tabOffset -= scroll * 20;

        if (tabOffset < 0)
            tabOffset = 0;
    }
    else if (currentTab && mouseY > 2 * BORDER_HEIGHT)
    {

        int scroll = event.wheel.y;

        if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
        {
            scroll = -scroll;
        }

        currentTab->scrollY -= scroll * 80;
        if (currentTab->scrollY < 0)
            currentTab->scrollY = 0;
    }
}

static void clearSearchBarText(void)
{
    char *empty = DBJ_CALLOC(1, 1);
    if (!empty)
        return;
    DBJ_FREE(search_bar.text);
    search_bar.text = empty;
    SDL_DestroyTexture(search_bar.t2);
    search_bar.t2 = nullptr;
    search_bar.tw = 0;
    search_bar.th = search_bar.dth;
    search_bar.selected = false;
    search_bar.cursor = 0;
    selectedSuggestion = -1;
}

static void textInput(SDL_Event event)
{
    SDL_Keymod mods = SDL_GetModState();
    if (search_bar.r1 && !(mods & KMOD_CTRL))
    {
        pushAddressUndo();
        if (search_bar.selected)
            clearSearchBarText();

        size_t len = strlen(search_bar.text);
        size_t len2 = strlen(event.text.text);
        size_t cursor = (size_t)search_bar.cursor;
        if (cursor > len)
            cursor = len;
        char *txt = DBJ_MALLOC(len + len2 + 1);
        if (!txt)
            return;
        memcpy(txt, search_bar.text, cursor);
        memcpy(txt + cursor, event.text.text, len2);
        memcpy(txt + cursor + len2, search_bar.text + cursor, len - cursor + 1);
        DBJ_FREE(search_bar.text);
        search_bar.text = txt;
        search_bar.cursor = (int)(cursor + len2);
        updateAddressTexture();
    }
}

/* Address-bar edit actions, shared by their Ctrl+key shortcuts and by
   the address-bar right-click context menu. */
static void addressBarSelectAll(void)
{
    if (search_bar.text && search_bar.text[0])
    {
        search_bar.selected = true;
        search_bar.cursor = (int)strlen(search_bar.text);
    }
}

static void addressBarCopy(void)
{
    if (search_bar.text)
        SDL_SetClipboardText(search_bar.text);
}

static void addressBarCut(void)
{
    if (search_bar.text)
        SDL_SetClipboardText(search_bar.text);
    pushAddressUndo();
    clearSearchBarText();
}

static void addressBarPaste(void)
{
    char *clip = SDL_GetClipboardText();
    defer { SDL_free(clip); }
    if (clip && clip[0])
    {
        pushAddressUndo();
        if (search_bar.selected)
            clearSearchBarText();

        size_t len = strlen(search_bar.text);
        size_t clipLen = strlen(clip);
        size_t cursor = (size_t)search_bar.cursor;
        if (cursor > len)
            cursor = len;
        char *txt = DBJ_MALLOC(len + clipLen + 1);
        if (txt)
        {
            memcpy(txt, search_bar.text, cursor);
            memcpy(txt + cursor, clip, clipLen);
            memcpy(txt + cursor + clipLen, search_bar.text + cursor, len - cursor + 1);
            DBJ_FREE(search_bar.text);
            search_bar.text = txt;
            search_bar.cursor = (int)(cursor + clipLen);
            updateAddressTexture();
        }
    }
}

static void addressBarUndo(void)
{
    if (addressUndoText)
    {
        char *previous = DBJ_STRDUP(search_bar.text ? search_bar.text : "");
        DBJ_FREE(search_bar.text);
        search_bar.text = addressUndoText;
        addressUndoText = previous;
        search_bar.selected = false;
        search_bar.cursor = (int)strlen(search_bar.text);
        updateAddressTexture();
    }
}

static void copyParsedHTML(void);
static void closeContextMenu(void);

static void keyDown(SDL_Event event, int *running)
{
    SDL_KeyCode key = event.key.keysym.sym;
    if ((event.key.keysym.mod & KMOD_CTRL) &&
        (event.key.keysym.mod & KMOD_SHIFT) &&
        key == SDLK_c)
    {
        copyParsedHTML();
    }

    if (search_bar.r1)
    {
        if (event.key.keysym.scancode == SDL_SCANCODE_BACKSPACE)
        {
            pushAddressUndo();
            if (search_bar.selected)
            {
                clearSearchBarText();
            }
            else
            {
                size_t len = strlen(search_bar.text);
                size_t cursor = (size_t)search_bar.cursor;
                if (cursor > len)
                    cursor = len;

                if (cursor > 0)
                {
                    size_t deleteFrom = utf8PrevBoundary(search_bar.text, cursor);
                    if (event.key.keysym.mod & KMOD_CTRL)
                    {
                        while (deleteFrom > 0 && search_bar.text[deleteFrom - 1] != ' ')
                            deleteFrom = utf8PrevBoundary(search_bar.text, deleteFrom);
                    }

                    size_t tailLen = len - cursor;
                    memmove(search_bar.text + deleteFrom, search_bar.text + cursor, tailLen + 1);
                    search_bar.cursor = (int)deleteFrom;

                    if (deleteFrom + tailLen == 0)
                    {
                        SDL_DestroyTexture(search_bar.t2);
                        search_bar.t2 = 0;
                        search_bar.tw = 0;
                        selectedSuggestion = -1;
                    }
                    else
                    {
                        updateAddressTexture();
                    }
                }
            }
        }

        if (key == SDLK_LEFT)
        {
            if (search_bar.selected)
            {
                search_bar.selected = false;
                search_bar.cursor = 0;
            }
            else
            {
                search_bar.cursor = (int)utf8PrevBoundary(search_bar.text, (size_t)search_bar.cursor);
            }
        }
        else if (key == SDLK_RIGHT)
        {
            if (search_bar.selected)
            {
                search_bar.selected = false;
                search_bar.cursor = (int)strlen(search_bar.text);
            }
            else
            {
                search_bar.cursor = (int)utf8NextBoundary(search_bar.text, (size_t)search_bar.cursor);
            }
        }
        else if (key == SDLK_HOME)
        {
            search_bar.selected = false;
            search_bar.cursor = 0;
        }
        else if (key == SDLK_END)
        {
            search_bar.selected = false;
            search_bar.cursor = (int)strlen(search_bar.text);
        }

        if (SHOW_SEARCH_SUGGESTION && (key == SDLK_DOWN || key == SDLK_UP))
        {
            size_t count = suggestion_count();
            if (count > 0)
            {
                if (key == SDLK_DOWN)
                {
                    if (selectedSuggestion + 1 < (int)count)
                        selectedSuggestion++;
                }
                else if (selectedSuggestion > -1)
                {
                    selectedSuggestion--;
                }
            }
        }

        if (key == SDLK_RETURN && search_bar.text && currentTab)
        {
            char *url = selectedSuggestion >= 0 ? suggestion_text_at(selectedSuggestion) : nullptr;
            if (!url)
                url = resolveAddressBarInput(search_bar.text);
            if (url)
                navigateTab(currentTab, url);
        }

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_a)
            addressBarSelectAll();

        if ((event.key.keysym.mod & KMOD_CTRL) && !(event.key.keysym.mod & KMOD_SHIFT) &&
            key == SDLK_c)
            addressBarCopy();

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_x)
            addressBarCut();

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_v)
            addressBarPaste();

        if ((event.key.keysym.mod & KMOD_CTRL) && key == SDLK_z)
            addressBarUndo();
    }

    if (key == SDLK_ESCAPE)
    {
        search_bar.r1 = false;
        search_bar.selected = false;
        SHOW_SEARCH_SUGGESTION = false;
        selectedSuggestion = -1;
        SHOW_SETTINGS_MENU = false;
        closeContextMenu();
    }

    if ((event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_e)
    {
        search_bar.r1 = true;
    }

    if ((event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_t)
    {
        addTab("New Tab", "");
    }

    if ((event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_w)
    {
        closeTab(currentTab);
        if (!currentTab)
            *running = 0;
    }

    if (tabHead && (event.key.keysym.mod & KMOD_CTRL) &&
        key >= SDLK_1 && key < SDLK_9)
    {
        int tab = key - SDLK_1;
        Tab *node = tabHead;
        int i = 0;
        for (; i < tab; i++)
        {
            if (!node->next)
                break;
            node = node->next;
        }
        currentTab = node;
    }

    if (tabHead && (event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_9)
    {
        currentTab = tabTail;
    }

    if (tabHead && (event.key.keysym.mod & KMOD_CTRL) && (event.key.keysym.mod & KMOD_SHIFT) &&
        key == SDLK_TAB)
    {
        if (currentTab->prev)
            currentTab = currentTab->prev;
        else
            currentTab = tabTail;
    }
    else if (tabHead && (event.key.keysym.mod & KMOD_CTRL) &&
             key == SDLK_TAB)
    {
        if (currentTab->next)
            currentTab = currentTab->next;
        else
            currentTab = tabHead;
    }
}

static void openGithub(void)
{
    if (!currentTab)
        return;
    char *url = DBJ_STRDUP("https://github.com/DBJDBJ/speculator");
    if (url)
        navigateTab(currentTab, url);
}

static void openHelp(void)
{
    if (!currentTab)
        return;
    char *url = DBJ_STRDUP("https://github.com/DBJDBJ/speculator/blob/main/README.md");
    if (url)
        navigateTab(currentTab, url);
}

static void printHistory(void)
{
    if (!currentTab)
        return;
    DBJ_LOG("History for current tab:");
    for (int k = 0; k < currentTab->backCount; k++)
        DBJ_LOG("  %s", currentTab->backStack[k]);
    DBJ_LOG("  %s (current)", currentTab->src);
    for (int k = currentTab->forwardCount - 1; k >= 0; k--)
        DBJ_LOG("  %s", currentTab->forwardStack[k]);
}

static void copyParsedHTML(void)
{
    if (!currentTab || currentTab->state != TAB_READY)
    {
        DBJ_WARN_LOG("Cannot copy parsed HTML: no page is ready");
        return;
    }
    serialized_html_ptr_result htmlResult = serialize_parsed_html(currentTab);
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
typedef enum
{
    CONTEXT_MENU_NONE,
    CONTEXT_MENU_ADDRESS,
    CONTEXT_MENU_PAGE
} ContextMenuKind;

typedef enum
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
    CTX_VIEW_SOURCE
} ContextMenuAction;

#define MAX_CONTEXT_MENU_ITEMS 5
#define CONTEXT_MENU_WIDTH 170
#define CONTEXT_MENU_ROW_HEIGHT 32

static ContextMenuKind contextMenuKind = CONTEXT_MENU_NONE;
static int contextMenuX = 0;
static int contextMenuY = 0;
static int contextMenuHoveredRow = -1;
static int contextMenuItemCount = 0;
static const char *contextMenuLabels[MAX_CONTEXT_MENU_ITEMS];
static ContextMenuAction contextMenuActions[MAX_CONTEXT_MENU_ITEMS];
static SDL_Texture *contextMenuTextures[MAX_CONTEXT_MENU_ITEMS];
static char *contextMenuLinkHref = nullptr;

static void closeContextMenu(void)
{
    contextMenuKind = CONTEXT_MENU_NONE;
    contextMenuHoveredRow = -1;
    DBJ_FREE(contextMenuLinkHref);
    contextMenuLinkHref = nullptr;
}

static SDL_Rect contextMenuRect(void)
{
    int height = contextMenuItemCount * CONTEXT_MENU_ROW_HEIGHT;
    int x = contextMenuX;
    int y = contextMenuY;
    if (x + CONTEXT_MENU_WIDTH > WINDOW_W)
        x = WINDOW_W - CONTEXT_MENU_WIDTH;
    if (y + height > WINDOW_H)
        y = WINDOW_H - height;
    return (SDL_Rect){x, y, CONTEXT_MENU_WIDTH, height};
}

static void rebuildContextMenuTextures(void)
{
    for (int row = 0; row < MAX_CONTEXT_MENU_ITEMS; row++)
    {
        SDL_DestroyTexture(contextMenuTextures[row]);
        contextMenuTextures[row] = nullptr;
    }
    for (int row = 0; row < contextMenuItemCount; row++)
    {
        dbj_ttf_lock();
        SDL_Surface *surface = TTF_RenderUTF8_Blended(poppins_regular, contextMenuLabels[row],
                                                      (SDL_Color){225, 225, 225, 255});
        dbj_ttf_unlock();
        if (!surface)
            continue;
        defer { SDL_FreeSurface(surface); }
        contextMenuTextures[row] = SDL_CreateTextureFromSurface(renderer, surface);
    }
}

static void openAddressContextMenu(int x, int y)
{
    contextMenuKind = CONTEXT_MENU_ADDRESS;
    contextMenuX = x;
    contextMenuY = y;
    contextMenuHoveredRow = -1;

    int row = 0;
    contextMenuLabels[row] = "Cut";
    contextMenuActions[row++] = CTX_CUT;
    contextMenuLabels[row] = "Copy";
    contextMenuActions[row++] = CTX_COPY;
    contextMenuLabels[row] = "Paste";
    contextMenuActions[row++] = CTX_PASTE;
    contextMenuLabels[row] = "Select All";
    contextMenuActions[row++] = CTX_SELECT_ALL;
    contextMenuItemCount = row;
    rebuildContextMenuTextures();

    search_bar.r1 = true;
}

/* tag's "href" attribute, as a fresh NUL-terminated copy for resolveURL() --
   dom_attr's value is a slice into the page source, never NUL-terminated.
   nullptr if tag is not an <a> or has no "href". Caller DBJ_FREE()s the result. */
static char *hrefAttrCopy(const dom_node *tag)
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

static void openPageContextMenu(int x, int y)
{
    contextMenuKind = CONTEXT_MENU_PAGE;
    contextMenuX = x;
    contextMenuY = y;
    contextMenuHoveredRow = -1;

    DBJ_FREE(contextMenuLinkHref);
    contextMenuLinkHref = nullptr;
    char *href = currentTab ? hrefAttrCopy(currentTab->hoveredLink) : nullptr;
    defer { DBJ_FREE(href); }
    if (href)
    {
        ResolvedUrlPtrResult resolved = resolveURL(currentTab->src, href);
        if (DBJ_RESULT_IS_FATAL(resolved))
        {
            DBJ_FATAL_LOG("Out of memory: openPageContextMenu: resolveURL failed: %s", resolved.err.message);
            exit(1);
        }
        if (DBJ_RESULT_IS_OK(resolved))
            contextMenuLinkHref = resolved.ok.my_value;
        else
            DBJ_WARN_LOG("openPageContextMenu: resolveURL failed: %s", resolved.err.message);
    }

    int row = 0;
    contextMenuLabels[row] = "Back";
    contextMenuActions[row++] = CTX_BACK;
    contextMenuLabels[row] = "Forward";
    contextMenuActions[row++] = CTX_FORWARD;
    contextMenuLabels[row] = "Reload";
    contextMenuActions[row++] = CTX_RELOAD;
    if (contextMenuLinkHref)
    {
        contextMenuLabels[row] = "Copy Link";
        contextMenuActions[row++] = CTX_COPY_LINK;
    }
    contextMenuLabels[row] = "View Source";
    contextMenuActions[row++] = CTX_VIEW_SOURCE;
    contextMenuItemCount = row;
    rebuildContextMenuTextures();
}

static void activateContextMenuRow(int row)
{
    if (row < 0 || row >= contextMenuItemCount)
        return;

    switch (contextMenuActions[row])
    {
    case CTX_ACTION_NONE:
        break;
    case CTX_CUT:
        addressBarCut();
        break;
    case CTX_COPY:
        addressBarCopy();
        break;
    case CTX_PASTE:
        addressBarPaste();
        break;
    case CTX_SELECT_ALL:
        addressBarSelectAll();
        break;
    case CTX_BACK:
        goBackTab(currentTab);
        break;
    case CTX_FORWARD:
        goForwardTab(currentTab);
        break;
    case CTX_RELOAD:
        reloadTab(currentTab);
        break;
    case CTX_COPY_LINK:
        if (contextMenuLinkHref)
            SDL_SetClipboardText(contextMenuLinkHref);
        break;
    case CTX_VIEW_SOURCE:
        copyParsedHTML();
        break;
    }
}

void drawContextMenu(void)
{
    if (contextMenuKind == CONTEXT_MENU_NONE)
        return;

    SDL_Rect menu = contextMenuRect();

    roundedBoxRGBA(renderer, menu.x, menu.y, menu.x + menu.w, menu.y + menu.h, 6,
                   MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);
    roundedRectangleRGBA(renderer, menu.x, menu.y, menu.x + menu.w, menu.y + menu.h, 6,
                         ACCENT_COLOR.r, ACCENT_COLOR.g, ACCENT_COLOR.b, ACCENT_COLOR.a);

    for (int row = 0; row < contextMenuItemCount; row++)
    {
        SDL_Rect rowRect = {menu.x + 2, menu.y + row * CONTEXT_MENU_ROW_HEIGHT, menu.w - 4, CONTEXT_MENU_ROW_HEIGHT};
        if (row == contextMenuHoveredRow)
        {
            SDL_SetRenderDrawColor(renderer, 71, 71, 71, 255);
            SDL_RenderFillRect(renderer, &rowRect);
        }

        if (!contextMenuTextures[row])
            continue;
        int textWidth, textHeight;
        SDL_QueryTexture(contextMenuTextures[row], nullptr, nullptr, &textWidth, &textHeight);
        SDL_Rect textRect = {
            rowRect.x + BORDER_PADDING * 2,
            rowRect.y + (CONTEXT_MENU_ROW_HEIGHT - textHeight) / 2,
            textWidth,
            textHeight};
        SDL_RenderCopy(renderer, contextMenuTextures[row], nullptr, &textRect);
    }
}

static int handleSettingsMenuClick(int x, int y, int *running)
{
    if (!SHOW_SETTINGS_MENU)
        return 0;

    SDL_Rect menu = settings_menu_rect();
    if (x < menu.x || x >= menu.x + menu.w || y < menu.y || y >= menu.y + menu.h)
    {
        SHOW_SETTINGS_MENU = false;
        return 1;
    }

    int rowHeight = settings_row_height();
    int row = rowHeight ? (y - menu.y) / rowHeight : -1;
    SHOW_SETTINGS_MENU = false;

    switch (row)
    {
    case 0:
        addTab("New Tab", "");
        break;
    case 1:
        printHistory();
        break;
    case 2:
        openGithub();
        break;
    case 3:
        copyParsedHTML();
        break;
    case 4:
        openHelp();
        break;
    case 5:
        break;
    case 6:
        *running = 0;
        break;
    default:
        break;
    }
    return 1;
}

static void mouseDown(SDL_Event event, int *running)
{
    int x = event.motion.x, y = event.motion.y;

    if (event.button.button == SDL_BUTTON_RIGHT)
    {
        SDL_Rect addressRect = address_bar_rect();
        if (y > BORDER_HEIGHT && y < 2 * BORDER_HEIGHT &&
            x > addressRect.x && x < addressRect.x + addressRect.w &&
            y > addressRect.y && y < addressRect.y + addressRect.h)
            openAddressContextMenu(x, y);
        else if (currentTab && y > 2 * BORDER_HEIGHT)
            openPageContextMenu(x, y);
        else
            closeContextMenu();
        return;
    }

    if (contextMenuKind != CONTEXT_MENU_NONE)
    {
        SDL_Rect menu = contextMenuRect();
        if (x >= menu.x && x < menu.x + menu.w && y >= menu.y && y < menu.y + menu.h)
            activateContextMenuRow((y - menu.y) / CONTEXT_MENU_ROW_HEIGHT);
        closeContextMenu();
        return;
    }

    IsMouseDown = 1;

    if (handleSettingsMenuClick(x, y, running))
        return;

    char *suggestion = suggestion_at(x, y);
    if (suggestion)
    {
        int taken = currentTab != nullptr;
        defer { if (!taken) DBJ_FREE(suggestion); }
        if (taken)
            navigateTab(currentTab, suggestion);
        SHOW_SEARCH_SUGGESTION = false;
        selectedSuggestion = -1;
        return;
    }

    SDL_Rect scrollThumb;
    if (currentTab && vertical_scrollbar_rect(currentTab, &scrollThumb) &&
        x >= scrollThumb.x && x < scrollThumb.x + scrollThumb.w &&
        y >= scrollThumb.y && y < scrollThumb.y + scrollThumb.h)
    {
        draggingScrollbar = 1;
        dragStartMouseY = y;
        dragStartScrollY = currentTab->scrollY;
        return;
    }

    if (y > BORDER_HEIGHT && y < 2 * BORDER_HEIGHT)
    {
        SDL_Rect addressRect = address_bar_rect();
        if (x > addressRect.x && x < addressRect.x + addressRect.w && y > addressRect.y && y < addressRect.y + addressRect.h)
        {
            if (!search_bar.r1 && search_bar.text[0])
            {
                search_bar.selected = true;
                search_bar.cursor = (int)strlen(search_bar.text);
            }
            else
            {
                search_bar.selected = false;
                search_bar.cursor = address_cursor_from_x(search_bar.text, x);
            }
            search_bar.r1 = true;
        }
        else
        {
            search_bar.r1 = false;
            search_bar.selected = false;
            SHOW_SEARCH_SUGGESTION = false;
            selectedSuggestion = -1;
        }

        SDL_Rect backRect = {2 * BORDER_PADDING, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect forwardRect = {5 * BORDER_PADDING + BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect reloadRect = {8 * BORDER_PADDING + 2 * BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect homeRect = {11 * BORDER_PADDING + 3 * BORDER_ICON_H, 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};
        SDL_Rect starRect = {WINDOW_W - (7 * BORDER_PADDING + 2 * BORDER_ICON_H), 3 * BORDER_HEIGHT / 2 - BORDER_ICON_H / 2, BORDER_ICON_H, BORDER_ICON_H};

        if (x > backRect.x && x < backRect.x + backRect.w && y > backRect.y && y < backRect.y + backRect.h)
        {
            goBackTab(currentTab);
        }
        else if (x > forwardRect.x && x < forwardRect.x + forwardRect.w && y > forwardRect.y && y < forwardRect.y + forwardRect.h)
        {
            goForwardTab(currentTab);
        }
        else if (x > reloadRect.x && x < reloadRect.x + reloadRect.w && y > reloadRect.y && y < reloadRect.y + reloadRect.h)
        {
            reloadTab(currentTab);
        }
        else if (currentTab && x > homeRect.x && x < homeRect.x + homeRect.w && y > homeRect.y && y < homeRect.y + homeRect.h)
        {
            char *url = DBJ_STRDUP(dbj_config.home_url[0] ? dbj_config.home_url : "file://pages/chapter.html");
            if (url)
                navigateTab(currentTab, url);
        }
        else if (currentTab && x > starRect.x && x < starRect.x + starRect.w && y > starRect.y && y < starRect.y + starRect.h)
        {
            currentTab->bookmarked = !currentTab->bookmarked;
        }
    }
    else
    {
        search_bar.r1 = false;
        search_bar.selected = false;
        SHOW_SEARCH_SUGGESTION = false;
        selectedSuggestion = -1;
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
        int tabX = MENU_BUTTON_WIDTH + 2 * BORDER_PADDING - tabOffset;
        Tab *ptr = tabHead;
        while (ptr != nullptr)
        {
            Tab *next = ptr->next;
            int tabW = tabWidth(ptr);

            int closeCenterX = tabX + tabW - 2 * BORDER_PADDING - BORDER_ICON_H / 2;
            int dx = x - closeCenterX;
            int dy = y - BORDER_HEIGHT / 2;

            if (dx * dx + dy * dy <= (BORDER_ICON_H) * (BORDER_ICON_H))
            {
                closeTab(ptr);
            }
            else if (x > tabX && x < tabX + tabW && y > BORDER_PADDING * 1.3 && y < BORDER_HEIGHT - BORDER_PADDING)
            {
                currentTab = ptr;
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
            tabOffset -= TAB_WIDTH;
            if (tabOffset < 0)
                tabOffset = 0;
        }
        else if ((x - r2.x) * (x - r2.x) + (y - r2.y) * (y - r2.y) <= (BORDER_ICON_H / 2 + 5) * (BORDER_ICON_H / 2 + 5))
        {
            tabOffset += TAB_WIDTH;
        }
    }

    if (y > 2 * BORDER_HEIGHT)
    {
        if (currentTab && currentTab->hoveredLink)
        {
            char *href = hrefAttrCopy(currentTab->hoveredLink);
            defer { DBJ_FREE(href); }
            if (href)
            {
                char *url = nullptr;
                ResolvedUrlPtrResult resolved = resolveURL(currentTab->src, href);
                if (DBJ_RESULT_IS_FATAL(resolved))
                {
                    DBJ_FATAL_LOG("Out of memory: mouseDown: resolveURL failed: %s", resolved.err.message);
                    exit(1);
                }
                if (DBJ_RESULT_IS_OK(resolved))
                    url = resolved.ok.my_value;
                else
                    DBJ_WARN_LOG("mouseDown: resolveURL failed: %s", resolved.err.message);

                if (url)
                {
                    DBJ_LOG("navigating to %s", url);
                    navigateTab(currentTab, url);
                }
            }
        }
        else if (currentTab && currentTab->hoveredDetails)
            toggle_details(currentTab, currentTab->hoveredDetails);
    }
}

static void mouseMotion(SDL_Event event)
{
    int x = event.motion.x, y = event.motion.y;
    MouseX = x;
    MouseY = y;

    if (draggingScrollbar && currentTab)
    {
        SDL_Rect thumb;
        if (vertical_scrollbar_rect(currentTab, &thumb))
        {
            int viewHeight = WINDOW_H - 2 * BORDER_HEIGHT;
            int trackRange = viewHeight - thumb.h;
            int scrollRange = currentTab->MAXHEIGHT - viewHeight;
            if (trackRange > 0 && scrollRange > 0)
            {
                int deltaY = y - dragStartMouseY;
                int newScrollY = dragStartScrollY + (int)((double)deltaY / trackRange * scrollRange);
                if (newScrollY < 0)
                    newScrollY = 0;
                if (newScrollY > scrollRange)
                    newScrollY = scrollRange;
                currentTab->scrollY = newScrollY;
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

    if (contextMenuKind != CONTEXT_MENU_NONE)
    {
        SDL_Rect menu = contextMenuRect();
        if (x >= menu.x && x < menu.x + menu.w && y >= menu.y && y < menu.y + menu.h)
            contextMenuHoveredRow = (y - menu.y) / CONTEXT_MENU_ROW_HEIGHT;
        else
            contextMenuHoveredRow = -1;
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

    hoveredCloseTab = nullptr;
    if (y < BORDER_HEIGHT + 50)
    {
        int tabX = MENU_BUTTON_WIDTH + 2 * BORDER_PADDING - tabOffset;
        for (Tab *ptr = tabHead; ptr; ptr = ptr->next)
        {
            int tabW = tabWidth(ptr);
            int closeCenterX = tabX + tabW - 2 * BORDER_PADDING - BORDER_ICON_H / 2;
            int dx = x - closeCenterX;
            int dy = y - BORDER_HEIGHT / 2;

            if (dx * dx + dy * dy <= (BORDER_ICON_H) * (BORDER_ICON_H))
            {
                hoveredCloseTab = ptr;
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

void handleEvent(SDL_Event event, int *running)
{
    SDL_GetMouseState(&MouseX, &MouseY);
    MouseInitialized = 1;

    switch (event.type)
    {
    case SDL_MOUSEWHEEL:
        wheel(event, MouseY);
        break;
    case SDL_TEXTINPUT:
        textInput(event);
        break;
    case SDL_KEYDOWN:
        keyDown(event, running);
        break;
    case SDL_MOUSEBUTTONDOWN:
        mouseDown(event, running);
        break;
    case SDL_MOUSEBUTTONUP:
        IsMouseDown = 0;
        draggingScrollbar = 0;
        break;
    case SDL_MOUSEMOTION:
        mouseMotion(event);
        break;
    case SDL_WINDOWEVENT:
        if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
            event.window.event == SDL_WINDOWEVENT_MAXIMIZED ||
            event.window.event == SDL_WINDOWEVENT_RESTORED)
        {
            update_window_size(); /* pages follow when they are drawn: fit_page() */
        }
        break;
    }
}
