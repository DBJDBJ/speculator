#include "browser/events.h"
#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "browser/tabs.h"
#include "HTML/parser.h"
#include "network/network.h"
#include "utils/mouse.h"
#include "utils/dbj_browser_log.h"

#include <dbj_defer.h>

static int draggingScrollbar = 0;
static int dragStartMouseY = 0;
static int dragStartScrollY = 0;

/* One-level undo for the address bar: holds the text as it was just
   before the edit in progress, so Ctrl+Z can swap it back in (and,
   pressed again, swap forward -- a toggle rather than a full stack). */
static char *addressUndoText = nullptr;

static void pushAddressUndo(void)
{
    char *copy = strdup(searchBar.text ? searchBar.text : "");
    if (!copy)
        return;
    free(addressUndoText);
    addressUndoText = copy;
}

static void updateAddressTexture(void)
{
    SDL_Surface *surface = TTF_RenderUTF8_Blended(poppins_regular, searchBar.text,
                                                  (SDL_Color){205, 205, 205, 255});
    if (!surface)
        return;
    defer { SDL_FreeSurface(surface); }

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroyTexture(searchBar.t2);
    searchBar.t2 = texture;
    searchBar.tw = surface->w;
    searchBar.th = surface->h;
    SHOW_SEARCH_SUGGESTION = 1;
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

    char *copy = strdup(currentTab->src ? currentTab->src : "");
    if (!copy)
        return;

    lastSyncedTab = currentTab;
    lastSyncedSrc = currentTab->src;

    free(searchBar.text);
    searchBar.text = copy;
    searchBar.r1 = 0;
    searchBar.selected = 0;
    updateAddressTexture();
    SHOW_SEARCH_SUGGESTION = 0;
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
    char *empty = calloc(1, 1);
    if (!empty)
        return;
    free(searchBar.text);
    searchBar.text = empty;
    SDL_DestroyTexture(searchBar.t2);
    searchBar.t2 = nullptr;
    searchBar.tw = 0;
    searchBar.selected = 0;
    selectedSuggestion = -1;
}

static void textInput(SDL_Event event)
{
    SDL_Keymod mods = SDL_GetModState();
    if (searchBar.r1 == 1 && !(mods & KMOD_CTRL))
    {
        pushAddressUndo();
        if (searchBar.selected)
            clearSearchBarText();

        size_t len = strlen(searchBar.text);
        size_t len2 = strlen(event.text.text);
        char *txt = realloc(searchBar.text, len + len2 + 1);
        if (!txt)
            return;
        searchBar.text = txt;
        strcat(searchBar.text, event.text.text);
        updateAddressTexture();
    }
}

/* Address-bar edit actions, shared by their Ctrl+key shortcuts and by
   the address-bar right-click context menu. */
static void addressBarSelectAll(void)
{
    if (searchBar.text && searchBar.text[0])
        searchBar.selected = 1;
}

static void addressBarCopy(void)
{
    if (searchBar.text)
        SDL_SetClipboardText(searchBar.text);
}

static void addressBarCut(void)
{
    if (searchBar.text)
        SDL_SetClipboardText(searchBar.text);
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
        if (searchBar.selected)
            clearSearchBarText();

        size_t len = strlen(searchBar.text);
        size_t clipLen = strlen(clip);
        char *txt = realloc(searchBar.text, len + clipLen + 1);
        if (txt)
        {
            searchBar.text = txt;
            strcat(searchBar.text, clip);
            updateAddressTexture();
        }
    }
}

static void addressBarUndo(void)
{
    if (addressUndoText)
    {
        char *previous = strdup(searchBar.text ? searchBar.text : "");
        free(searchBar.text);
        searchBar.text = addressUndoText;
        addressUndoText = previous;
        searchBar.selected = 0;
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

    if (searchBar.r1)
    {
        if (event.key.keysym.scancode == SDL_SCANCODE_BACKSPACE)
        {
            pushAddressUndo();
            if (searchBar.selected)
            {
                clearSearchBarText();
            }
            else
            {
                size_t len = strlen(searchBar.text);
                if (len > 0)
                {
                    if (event.key.keysym.mod & KMOD_CTRL)
                    {
                        while (len > 1 && searchBar.text[len - 2] != ' ')
                        {
                            len--;
                        }
                    }
                    searchBar.text[len - 1] = '\0';

                    if (len == 1)
                    {
                        SDL_DestroyTexture(searchBar.t2);
                        searchBar.t2 = 0;
                        searchBar.tw = 0;
                        selectedSuggestion = -1;
                    }
                    else
                    {
                        updateAddressTexture();
                    }
                }
            }
        }

        if (SHOW_SEARCH_SUGGESTION && (key == SDLK_DOWN || key == SDLK_UP))
        {
            size_t count = suggestionCount();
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

        if (key == SDLK_RETURN && searchBar.text && currentTab)
        {
            char *url = selectedSuggestion >= 0 ? suggestionTextAt(selectedSuggestion) : nullptr;
            if (!url)
                url = strdup(searchBar.text);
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
        searchBar.r1 = 0;
        searchBar.selected = 0;
        SHOW_SEARCH_SUGGESTION = 0;
        selectedSuggestion = -1;
        SHOW_SETTINGS_MENU = 0;
        closeContextMenu();
    }

    if ((event.key.keysym.mod & KMOD_CTRL) &&
        key == SDLK_e)
    {
        searchBar.r1 = 1;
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
    char *url = strdup("https://github.com/DBJDBJ/speculator");
    if (url)
        navigateTab(currentTab, url);
}

static void openHelp(void)
{
    if (!currentTab)
        return;
    char *url = strdup("https://github.com/DBJDBJ/speculator/blob/main/santra_inheritance/docs/usage.md");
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
        DBJ_ERR_LOG("Cannot copy parsed HTML: no page is ready");
        return;
    }
    SerializedHtmlPtrResult htmlResult = serializeParsedHTML(currentTab);
    if (dbj_result_is_err(htmlResult))
    {
        DBJ_ERR_LOG("Failed to serialize parsed HTML: %s", dbj_result_message(SerializedHtmlPtr, htmlResult));
        return;
    }
    char *html = htmlResult.SerializedHtmlPtr_OK.my_value;
    defer { free(html); }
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
    free(contextMenuLinkHref);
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
        SDL_Surface *surface = TTF_RenderUTF8_Blended(poppins_regular, contextMenuLabels[row],
                                                      (SDL_Color){225, 225, 225, 255});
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

    searchBar.r1 = 1;
}

static void openPageContextMenu(int x, int y)
{
    contextMenuKind = CONTEXT_MENU_PAGE;
    contextMenuX = x;
    contextMenuY = y;
    contextMenuHoveredRow = -1;

    free(contextMenuLinkHref);
    contextMenuLinkHref = nullptr;
    if (currentTab && currentTab->hoveredElement &&
        !strcasecmp(currentTab->hoveredElement->tag->name, "a") &&
        currentTab->hoveredElement->tag->attr_href)
    {
        ResolvedUrlPtrResult resolved = resolveURL(currentTab->src, currentTab->hoveredElement->tag->attr_href);
        if (dbj_result_is_ok(resolved))
            contextMenuLinkHref = resolved.ResolvedUrlPtr_OK.my_value;
        else
            DBJ_ERR_LOG("openPageContextMenu: resolveURL failed: %s", dbj_result_message(ResolvedUrlPtr, resolved));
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

    SDL_Rect menu = settingsMenuRect();
    if (x < menu.x || x >= menu.x + menu.w || y < menu.y || y >= menu.y + menu.h)
    {
        SHOW_SETTINGS_MENU = 0;
        return 1;
    }

    int rowHeight = settingsRowHeight();
    int row = rowHeight ? (y - menu.y) / rowHeight : -1;
    SHOW_SETTINGS_MENU = 0;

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
        SDL_Rect addressRect = addressBarRect();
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

    char *suggestion = suggestionAt(x, y);
    if (suggestion)
    {
        int taken = currentTab != nullptr;
        defer { if (!taken) free(suggestion); }
        if (taken)
            navigateTab(currentTab, suggestion);
        SHOW_SEARCH_SUGGESTION = 0;
        selectedSuggestion = -1;
        return;
    }

    SDL_Rect scrollThumb;
    if (currentTab && verticalScrollbarRect(currentTab, &scrollThumb) &&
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
        SDL_Rect addressRect = addressBarRect();
        if (x > addressRect.x && x < addressRect.x + addressRect.w && y > addressRect.y && y < addressRect.y + addressRect.h)
        {
            if (!searchBar.r1 && searchBar.text[0])
                searchBar.selected = 1;
            searchBar.r1 = 1;
        }
        else
        {
            searchBar.r1 = 0;
            searchBar.selected = 0;
            SHOW_SEARCH_SUGGESTION = 0;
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
            char *url = strdup("file://pages/chapter.html");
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
        searchBar.r1 = 0;
        searchBar.selected = 0;
        SHOW_SEARCH_SUGGESTION = 0;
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
        int i = 0;
        Tab *ptr = tabHead;
        while (ptr != nullptr)
        {

            int a = MENU_BUTTON_WIDTH + TAB_WIDTH * i + 2 * BORDER_PADDING * (i + 1) + BORDER_ICON_H / 2 - tabOffset;

            int dx = x - (a + TAB_WIDTH - 2 * BORDER_PADDING - BORDER_ICON_H);
            int dy = y - BORDER_HEIGHT / 2;

            if (dx * dx + dy * dy <= (BORDER_ICON_H) * (BORDER_ICON_H))
            {
                Tab *next = ptr->next;
                closeTab(ptr);
                i++;
                ptr = next;
                continue;
            }

            if (x > MENU_BUTTON_WIDTH + BORDER_PADDING * 2 * (i + 1) + TAB_WIDTH * i - tabOffset && x < MENU_BUTTON_WIDTH + BORDER_PADDING * 2 * (i + 1) + TAB_WIDTH * (i + 1) - tabOffset && y > BORDER_PADDING * 1.3 && y < BORDER_HEIGHT - BORDER_PADDING)
            {
                currentTab = ptr;
            }

            i++;
            ptr = ptr->next;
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
        if (currentTab && currentTab->hoveredElement && !strcasecmp(currentTab->hoveredElement->tag->name, "a"))
        {

            if (currentTab && currentTab->hoveredElement->tag->attr_href)
            {
                char *href = currentTab->hoveredElement->tag->attr_href;
                char *url = nullptr;
                if (href)
                {
                    ResolvedUrlPtrResult resolved = resolveURL(currentTab->src, href);
                    if (dbj_result_is_ok(resolved))
                        url = resolved.ResolvedUrlPtr_OK.my_value;
                    else
                        DBJ_ERR_LOG("mouseDown: resolveURL failed: %s", dbj_result_message(ResolvedUrlPtr, resolved));
                }

                if (url)
                {
                    DBJ_LOG("navigating to %s", url);
                    navigateTab(currentTab, url);
                }
            }
        }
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
        if (verticalScrollbarRect(currentTab, &thumb))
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
        borderIcons.r8 = (x > menuRect.x && x < menuRect.x + menuRect.w && y > menuRect.y && y < menuRect.y + menuRect.h);
    }
    else
    {
        borderIcons.r8 = 0;
    }

    if (SHOW_SETTINGS_MENU)
    {
        SDL_Rect menu = settingsMenuRect();
        int rowHeight = settingsRowHeight();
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

        searchIcons.r1 = (x > backRect.x && x < backRect.x + backRect.w && y > backRect.y && y < backRect.y + backRect.h);
        searchIcons.r2 = (x > forwardRect.x && x < forwardRect.x + forwardRect.w && y > forwardRect.y && y < forwardRect.y + forwardRect.h);
        searchIcons.r3 = (x > reloadRect.x && x < reloadRect.x + reloadRect.w && y > reloadRect.y && y < reloadRect.y + reloadRect.h);
        searchIcons.r9 = (x > homeRect.x && x < homeRect.x + homeRect.w && y > homeRect.y && y < homeRect.y + homeRect.h);
        searchIcons.r4 = (x > starRect.x && x < starRect.x + starRect.w && y > starRect.y && y < starRect.y + starRect.h);
    }
    else
    {
        searchIcons.r1 = searchIcons.r2 = searchIcons.r3 = searchIcons.r4 = searchIcons.r9 = 0;
    }

    hoveredCloseTab = nullptr;
    if (y < BORDER_HEIGHT + 50)
    {
        int i = 0;
        for (Tab *ptr = tabHead; ptr; ptr = ptr->next, i++)
        {
            int a = MENU_BUTTON_WIDTH + TAB_WIDTH * i + 2 * BORDER_PADDING * (i + 1) + BORDER_ICON_H / 2 - tabOffset;
            int dx = x - (a + TAB_WIDTH - 2 * BORDER_PADDING - BORDER_ICON_H);
            int dy = y - BORDER_HEIGHT / 2;

            if (dx * dx + dy * dy <= (BORDER_ICON_H) * (BORDER_ICON_H))
            {
                hoveredCloseTab = ptr;
                break;
            }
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
            borderIcons.r2 = 1;
        }
        else
        {
            borderIcons.r2 = 0;
        }

        if ((x - r2.x) * (x - r2.x) + (y - r2.y) * (y - r2.y) <= (BORDER_ICON_H / 2 + 5) * (BORDER_ICON_H / 2 + 5))
        {
            borderIcons.r4 = 1;
        }
        else
        {
            borderIcons.r4 = 0;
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
            updateWindowSize();
            if (currentTab && currentTab->state == TAB_READY)
            {
                double width = 0, height = 0;
                BFCLayout(currentTab->LAYOUT, 0, 0, &width, &height, 0, 0);
                currentTab->MAXHEIGHT = currentTab->LAYOUT ? currentTab->LAYOUT->layout.h : 0;
            }
        }
        break;
    }
}
