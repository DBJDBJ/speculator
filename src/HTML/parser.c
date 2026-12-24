#include "HTML/parser.h"
#include "HTML/utils.h"
#include "browser/tabs.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "HTML/tokenizer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_tab_pool.h"

#include <dbj_defer.h>

/* classes, styleContentNodes, attributes and the TagNode itself all
   come out of tab->pool now, and are reclaimed in one shot when the
   pool is destroyed below -- walking the tree to free them one at a
   time would be pointless work undone by that single destroy. text
   and contentStorage are the two fields still sourced from the plain
   heap (word/glyph layout stays off the pool by design; contentStorage
   is handed over from the tokenizer's own heap buffer), so those are
   the only ones a teardown walk still has to release. */
static void freeDOMLeaves(TagNode *node)
{
    while (node)
    {
        freeDOMLeaves(node->child);
        freeText(node->text);
        free(node->contentStorage);
        node = node->next;
    }
}

void freePage(Tab *tab)
{
    freeLayout(tab->layoutAllocations);
    tab->layoutAllocations = nullptr;
    tab->LAYOUT = nullptr;
    tab->hoveredElement = nullptr;

    freeDOMLeaves(tab->DOM);
    tab->DOM = nullptr;
    tab->CSOM = nullptr;
    while (tab->stylenodes)
    {
        StyleNode *style = tab->stylenodes;
        tab->stylenodes = style->next;
        free(style->normalizedCSS);
        free(style);
    }

    tabPoolDestroy(&tab->pool, &tab->poolBlock);

    SDL_FreeSurface(tab->titleSurface);
    tab->titleSurface = nullptr;
    tab->MAXHEIGHT = 0;
}

static void appendChild(TagNode *parent, TagNode *child)
{
    if (!parent->child)
    {
        parent->child = child;
        return;
    }

    TagNode *last = parent->child;
    while (last->next)
        last = last->next;
    last->next = child;
    child->prev = last;
}

static int collectStylesheet(Tab *tab, TagNode *tag, const atomic_bool *cancelled)
{
    if (!tag->name)
        return 1;

    if (!strcasecmp(tag->name, "link"))
    {
        char *rel = getFromHashmap(tag->attributes, "rel");
        if (!rel || strcasecmp(rel, "stylesheet"))
            return 1;

        TagNode *text = tabCalloc(&tab->pool, 1, sizeof(*text));
        if (!text)
            return 0;

        char *href = getFromHashmap(tag->attributes, "href");
        char *url = nullptr;
        defer { free(url); }
        if (href)
        {
            ResolvedUrlPtrResult resolved = resolveURL(tab->src, href);
            if (dbj_result_is_ok(resolved))
                url = resolved.ResolvedUrlPtr_OK.my_value;
            else
                DBJ_ERR_LOG("collectStylesheet: resolveURL failed: %s", dbj_result_message(ResolvedUrlPtr, resolved));
        }
        text->contentStorage = url ? fetchUrlSync(url, cancelled) : nullptr;
        text->content = text->contentStorage;
        tag->child = text;
    }
    else if (strcasecmp(tag->name, "style"))
    {
        return 1;
    }

    StyleNode *style = calloc(1, sizeof(*style));
    if (!style)
        return 0;
    style->node = tag;
    style->next = tab->stylenodes;
    tab->stylenodes = style;
    return 1;
}

static int updateTitle(Tab *tab, TagNode *parent)
{
    if (!parent || !parent->name || strcasecmp(parent->name, "title"))
        return 1;

    if (!parent->child)
        return 0;

    TTF_Font *font = TTF_OpenFont("assets/Poppins/Poppins-Regular.ttf", BORDER_ICON_H + 1);
    if (!font)
        return 0;
    defer { TTF_CloseFont(font); }
    SDL_Surface *title = TTF_RenderUTF8_Blended(font, parent->child->content,
                                               (SDL_Color){255, 255, 255, 255});
    if (!title)
        return 0;
    SDL_FreeSurface(tab->titleSurface);
    tab->titleSurface = title;
    return 1;
}

static TagNode *closingParent(TagNode *parent, const char *name)
{
    for (TagNode *node = parent; node && node->parent; node = node->parent)
    {
        if (node->name && name && !strcmp(node->name, name))
            return node->parent;
    }
    return parent;
}

static int buildDOM(Tab *tab, ItemNode *tokens, const atomic_bool *cancelled)
{
    TagNode *parent = nullptr;
    for (ItemNode *token = tokens; token; token = token->next)
    {
        if (cancelled && atomic_load(cancelled))
            return 0;

        TagNode *tag = tabCalloc(&tab->pool, 1, sizeof(*tag));
        if (!tag)
            return 0;

        tag->parent = parent;
        tag->isText = token->isText;
        tag->isClosing = token->isClosing;
        tag->contentStorage = token->content;
        token->content = nullptr;
        tag->content = tag->contentStorage;
        parseTag(tag, &tab->pool);

        if (!tab->DOM)
        {
            tab->DOM = tag;
            parent = tag;
            continue;
        }

        if (!tag->isClosing)
        {
            appendChild(parent, tag);
            if (tag->isText)
                continue;
            parent = tag;
            if (!collectStylesheet(tab, tag, cancelled))
                return 0;
        }

        if (tag->isClosing || isVoidTag(tag->name))
        {
            int titleReady = updateTitle(tab, parent);
            parent = closingParent(parent, tag->name);
            if (tag->isClosing)
            {
                /* A closing tag is a standalone marker, never linked
                   into the tree: parseTag returns right after setting
                   its name for one of these, so name and
                   contentStorage are the only two fields it can have
                   acquired. Release both now instead of waiting for
                   the tab's pool to be torn down at page end. */
                free(tag->contentStorage);
                tabFree(&tab->pool, tag->name);
                tabFree(&tab->pool, tag);
            }
            if (!titleReady)
                return 0;
        }
    }
    return 1;
}

static void applyStyles(Tab *tab, const atomic_bool *cancelled)
{
    for (StyleNode *style = tab->stylenodes; style; style = style->next)
    {
        if (cancelled && atomic_load(cancelled))
            return;

        if (!style->node->child || !style->node->child->content)
            continue;

        style->normalizedCSS = strdup(style->node->child->content);
        if (!style->normalizedCSS)
            continue;
        for (char *p = style->normalizedCSS; *p; p++)
        {
            if (*p == '\n' || *p == '\r' || *p == '\t')
                *p = ' ';
        }

        CSSBlockNodePtrResult rulesResult = parseFromStyle(style->normalizedCSS);
        if (dbj_result_is_err(rulesResult))
        {
            DBJ_ERR_LOG("applyStyles: parseFromStyle failed: %s", dbj_result_message(CSSBlockNodePtr, rulesResult));
            continue;
        }
        CSSBlockNode *rules = rulesResult.CSSBlockNodePtr_OK.my_value;
        defer { freeCSS(rules); }
        tab->CSOM = insertToCSS(tab->CSOM, rules, &tab->pool);
    }
    applyCSOMtoDOM(tab->DOM, tab->CSOM, &tab->pool);
    parseCSS(tab->DOM);
}

void createDOM(const char *source, Tab *tab, const atomic_bool *cancelled)
{
    if (!source || (cancelled && atomic_load(cancelled)))
        return;

    ItemNodePtrResult tokensResult = tokenizeHTML(source);
    if (dbj_result_is_err(tokensResult))
    {
        DBJ_ERR_LOG("createDOM: tokenizeHTML failed: %s", dbj_result_message(ItemNodePtr, tokensResult));
        freePage(tab);
        return;
    }

    ItemNode *tokens = tokensResult.ItemNodePtr_OK.my_value;
    defer { freeTokens(tokens); }
    int built = buildDOM(tab, tokens, cancelled);
    if (!built)
    {
        if (!cancelled || !atomic_load(cancelled))
            DBJ_ERR_LOG("createDOM: failed to build document");
        freePage(tab);
        return;
    }

    applyStyles(tab, cancelled);
    if (!cancelled || !atomic_load(cancelled))
        buildLayout(tab);
}
