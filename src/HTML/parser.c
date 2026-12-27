#include "HTML/parser.h"
#include "HTML/dom_node.h"
#include "HTML/utils.h"
#include "CSS/parser.h"
#include "CSS/selectors.h"
#include "browser/tabs.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdlib.h>
#include <string.h>

void freePage(Tab *tab)
{
    freeLayout(tab->layoutAllocations);
    tab->layoutAllocations = nullptr;
    tab->LAYOUT = nullptr;
    tab->hoveredElement = nullptr;

    dom_free(tab->DOM);
    tab->DOM = nullptr;
    css_rules_free(tab->CSOM);
    tab->CSOM = nullptr;
    while (tab->stylenodes)
    {
        StyleNode *style = tab->stylenodes;
        tab->stylenodes = style->next;
        DBJ_FREE(style->normalizedCSS);
        DBJ_FREE(style);
    }

    SDL_FreeSurface(tab->titleSurface);
    tab->titleSurface = nullptr;
    tab->MAXHEIGHT = 0;
}

/* Attaches a new DOM_TEXT child of parent holding its own plain-malloc'd copy of
   text -- the allocator dom_free() frees every text node's 'owned' with, whatever
   allocator the text originally came from (fetchUrlSync's result, used below, is
   DBJ_MALLOC'd: a different allocator that must not reach dom_free's plain free()).
   Does nothing (and succeeds) if text is nullptr, e.g. a failed fetch. */
static bool attachTextChild(dom_node *parent, const char *text)
{
    if (!text)
        return true;

    size_t len = strlen(text);
    char *owned = malloc(len);
    if (!owned)
        return false;
    memcpy(owned, text, len);

    dom_node *child = calloc(1, sizeof(*child));
    if (!child)
    {
        free(owned);
        return false;
    }
    child->kind = DOM_TEXT;
    child->text.content = slice_make(len, owned);
    child->text.owned = owned;
    dom_append(parent, child);
    return true;
}

static bool insideNoscript(const dom_node *tag)
{
    for (const dom_node *node = tag->parent; node; node = node->parent)
    {
        if (slice_is(node->element.name, "noscript"))
            return true;
    }
    return false;
}

/* <link rel=stylesheet>: fetches "href" synchronously and attaches the fetched CSS
   as a text child, same shape as a <style> tag's own parsed text child, so
   applyStyles() below and serialize.c's reserialization can treat both alike.
   <style>: no fetch, just records a StyleNode pointing at the tag that dom_parse()
   already gave a text child to. Any other tag: not a stylesheet, nothing to do.
   Two kinds are skipped, as a browser with scripting on skips them: anything inside
   <noscript>, and an "alternate" stylesheet, which only applies if the user picks it. */
static bool collectStylesheet(Tab *tab, dom_node *tag, const atomic_bool *cancelled)
{
    if (insideNoscript(tag))
        return true;

    if (tag->element.html.enum_ == HTML_ELEMENT_LINK)
    {
        const dom_attr *rel = dom_attr_find(tag->element.attrs, "rel");
        if (!rel || !slice_has_word(rel->value, "stylesheet") || slice_has_word(rel->value, "alternate"))
            return true;

        const dom_attr *href = dom_attr_find(tag->element.attrs, "href");
        char *url = nullptr;
        defer { DBJ_FREE(url); }
        if (href)
        {
            size_t hrefLen = slice_len(href->value);
            char *hrefText = DBJ_MALLOC(hrefLen + 1);
            if (hrefText)
            {
                memcpy(hrefText, slice_ptr(href->value), hrefLen);
                hrefText[hrefLen] = '\0';
                defer { DBJ_FREE(hrefText); }

                ResolvedUrlPtrResult resolved = resolveURL(tab->src, hrefText);
                if (DBJ_RESULT_IS_FATAL(resolved))
                {
                    DBJ_FATAL_LOG("Out of memory: collectStylesheet: resolveURL failed: %s", resolved.err.message);
                    exit(1);
                }
                if (DBJ_RESULT_IS_OK(resolved))
                    url = resolved.ok.my_value;
                else
                    DBJ_WARN_LOG("collectStylesheet: resolveURL failed: %s", resolved.err.message);
            }
        }

        char *fetched = url ? fetchUrlSync(url, cancelled) : nullptr;
        defer { DBJ_FREE(fetched); }
        if (!attachTextChild(tag, fetched))
            return false;
    }
    else if (tag->element.html.enum_ != HTML_ELEMENT_STYLE)
    {
        return true;
    }

    StyleNode *style = DBJ_CALLOC(1, sizeof(*style));
    if (!style)
        return false;
    style->node = tag;
    style->next = tab->stylenodes;
    tab->stylenodes = style;
    return true;
}

/* speculator.ini's render_images, off by default: fetches an <img>'s "src" and
   decodes it, both for its real pixel size (so style.c can size the placeholder
   box to it instead of the generic replaced-element default) and, now, to
   actually paint it -- renderLayout() (src/renderer/layout.c) lazily turns the
   decoded surface into a texture and blits it into that same box on first paint.
   Any failure along the way (no "src", resolveURL failing, the fetch failing, or
   the bytes not decoding as an image SDL_image recognizes) leaves
   element.html.img at its zero-init, which is style.c's signal to fall back to
   the placeholder size, and renderLayout's to paint nothing but the placeholder
   box. */
static void collectImageSize(Tab *tab, dom_node *tag, const atomic_bool *cancelled)
{
    if (!dbj_config.render_images)
        return;

    const dom_attr *srcAttr = dom_attr_find(tag->element.attrs, "src");
    if (!srcAttr)
        return;

    size_t srcLen = slice_len(srcAttr->value);
    char *src = DBJ_MALLOC(srcLen + 1);
    if (!src)
        return;
    memcpy(src, slice_ptr(srcAttr->value), srcLen);
    src[srcLen] = '\0';
    defer { DBJ_FREE(src); }

    ResolvedUrlPtrResult resolved = resolveURL(tab->src, src);
    if (DBJ_RESULT_IS_FATAL(resolved))
    {
        DBJ_FATAL_LOG("Out of memory: collectImageSize: resolveURL failed: %s", resolved.err.message);
        exit(1);
    }
    if (!DBJ_RESULT_IS_OK(resolved))
    {
        DBJ_WARN_LOG("collectImageSize: resolveURL failed: %s", resolved.err.message);
        return;
    }
    char *url = resolved.ok.my_value;
    defer { DBJ_FREE(url); }

    BinaryFetch fetched = fetchUrlSyncBinary(url, cancelled);
    if (!fetched.data)
        return;
    defer { DBJ_FREE(fetched.data); }

    SDL_RWops *stream = SDL_RWFromConstMem(fetched.data, (int)fetched.size);
    if (!stream)
        return;

    SDL_Surface *decoded = IMG_Load_RW(stream, 1);
    if (!decoded)
        return;

    tag->element.html.img.pixelWidth = decoded->w;
    tag->element.html.img.pixelHeight = decoded->h;
    tag->element.html.img.surface = decoded;
}

/* speculator.ini's render_images, same flag collectImageSize checks: an inline
   <svg>'s own markup, unlike an <img>'s fetched "src", is already sitting right
   there in the page source -- element.outer is that element's own raw span, the
   opening '<' through its matching '>' inclusive of every descendant, set once by
   dom_parse() -- so SDL_image's bundled nanosvg decoder rasterizes it directly,
   no source-text cursor and no network fetch involved. svg's box size itself
   already comes from the element's own width/height attributes regardless of
   this flag; this only decides whether that box also gets real content painted
   into it, the same renderLayout()-side lazy texture conversion as
   collectImageSize's img. */
static void collectInlineSvgContent(dom_node *tag)
{
    if (!dbj_config.render_images)
        return;

    SDL_RWops *stream = SDL_RWFromConstMem(slice_ptr(tag->element.outer), (int)slice_len(tag->element.outer));
    if (!stream)
        return;

    SDL_Surface *decoded = IMG_Load_RW(stream, 1);
    if (!decoded)
        return;

    tag->element.html.svg.surface = decoded;
}

/* dom_raw() gives a <title> at most one child, a single text node holding
   everything between its open and close tag -- no embedded markup is possible,
   so unlike a general child walk this needs no DOM_ELEMENT/DOM_TEXT check.
   A missing or empty title is treated as a failure, same as the inherited
   behavior this replaces: a page whose title can't be rendered doesn't load. */
static bool updateTitle(Tab *tab, dom_node *titleTag)
{
    if (!titleTag->first)
        return false;

    size_t len = slice_len(titleTag->first->text.content);
    char *text = DBJ_MALLOC(len + 1);
    if (!text)
        return false;
    defer { DBJ_FREE(text); }
    memcpy(text, slice_ptr(titleTag->first->text.content), len);
    text[len] = '\0';

    dbj_ttf_lock();
    TTF_Font *font = TTF_OpenFont("assets/Poppins/Poppins-Regular.ttf", BORDER_ICON_H + 1);
    dbj_ttf_unlock();
    if (!font)
        return false;
    defer { dbj_ttf_lock(); TTF_CloseFont(font); dbj_ttf_unlock(); }

    dbj_ttf_lock();
    SDL_Surface *title = TTF_RenderUTF8_Blended(font, text, (SDL_Color){255, 255, 255, 255});
    dbj_ttf_unlock();
    if (!title)
        return false;

    SDL_FreeSurface(tab->titleSurface);
    tab->titleSurface = title;
    return true;
}

/* The old buildDOM() did this same work -- fetching stylesheets and images,
   decoding inline svg, rendering the title -- tag by tag as it tokenized, since
   token and tree were built together. dom_parse() builds the whole tree in one
   strict pass with no such hook, so this is a second pass straight after,
   visiting every element in the same document order collectStylesheet's
   StyleNode-prepending relied on. Exhaustive over HtmlElementEnum, not a
   default: a new kind this should special-case, or shouldn't, is a build
   decision -Wswitch-enum catches, not a silent no-op. */
static bool collectResources(Tab *tab, dom_node *root, const atomic_bool *cancelled)
{
    int depth = 0;
    for (dom_node *node = root; node; node = (dom_node *)dom_next(node, root, &depth))
    {
        if (cancelled && atomic_load(cancelled))
            return false;
        if (node->kind != DOM_ELEMENT)
            continue;

        switch (node->element.html.enum_)
        {
        case HTML_ELEMENT_LINK:
        case HTML_ELEMENT_STYLE:
            if (!collectStylesheet(tab, node, cancelled))
                return false;
            break;
        case HTML_ELEMENT_IMG:
            collectImageSize(tab, node, cancelled);
            break;
        case HTML_ELEMENT_SVG:
            collectInlineSvgContent(node);
            break;
        case HTML_ELEMENT_TITLE:
            if (!updateTitle(tab, node))
                return false;
            break;
        case HTML_ELEMENT_UNKNOWN:
        case HTML_ELEMENT_A:
        case HTML_ELEMENT_HEAD:
        case HTML_ELEMENT_SCRIPT:
        case HTML_ELEMENT_H1:
        case HTML_ELEMENT_H2:
        case HTML_ELEMENT_H3:
        case HTML_ELEMENT_H4:
        case HTML_ELEMENT_H5:
        case HTML_ELEMENT_H6:
        case HTML_ELEMENT_B:
        case HTML_ELEMENT_STRONG:
        case HTML_ELEMENT_P:
        case HTML_ELEMENT_BUTTON:
        case HTML_ELEMENT_SPAN:
        case HTML_ELEMENT_I:
        case HTML_ELEMENT_EM:
        case HTML_ELEMENT_U:
        case HTML_ELEMENT_TR:
        case HTML_ELEMENT_UL:
        case HTML_ELEMENT_OL:
        case HTML_ELEMENT_LI:
        case HTML_ELEMENT_HR:
        case HTML_ELEMENT_SMALL:
        case HTML_ELEMENT_INPUT:
        case HTML_ELEMENT_SELECT:
        case HTML_ELEMENT_TEXTAREA:
        case HTML_ELEMENT_LABEL:
        case HTML_ELEMENT_BLOCKQUOTE:
        case HTML_ELEMENT_PRE:
        case HTML_ELEMENT_CODE:
        case HTML_ELEMENT_CANVAS:
        case HTML_ELEMENT_IFRAME:
        case HTML_ELEMENT_VIDEO:
        case HTML_ELEMENT_AUDIO:
        case HTML_ELEMENT_HTML:
        case HTML_ELEMENT_BODY:
        case HTML_ELEMENT_BR:
        case HTML_ELEMENT_DOCTYPE:
            break;
        }
    }
    return true;
}

/* Overwrites every CSS comment with spaces, so nothing after this sees one.
   A comment mark inside a quoted string is text; a string ends at its line's end. */
static void blankComments(char *css)
{
    char quote = '\0';
    for (char *p = css; *p; p++)
    {
        if (quote)
        {
            if (*p == '\\' && p[1])
                p++;
            else if (*p == quote || *p == '\n')
                quote = '\0';
        }
        else if (*p == '"' || *p == '\'')
            quote = *p;
        else if (*p == '/' && p[1] == '*')
        {
            char *close = strstr(p + 2, "*/");
            char *stop = close ? close + 2 : p + strlen(p);
            memset(p, ' ', (size_t)(stop - p));
            p = stop - 1;
        }
    }
}

static void applyStyles(Tab *tab, const atomic_bool *cancelled)
{
    for (StyleNode *style = tab->stylenodes; style; style = style->next)
    {
        if (cancelled && atomic_load(cancelled))
            return;

        dom_node *text = style->node->first;
        if (!text || text->kind != DOM_TEXT)
            continue;

        size_t len = slice_len(text->text.content);
        style->normalizedCSS = DBJ_MALLOC(len + 1);
        if (!style->normalizedCSS)
            continue;
        memcpy(style->normalizedCSS, slice_ptr(text->text.content), len);
        style->normalizedCSS[len] = '\0';
        blankComments(style->normalizedCSS);
        for (char *p = style->normalizedCSS; *p; p++)
        {
            if (*p == '\n' || *p == '\r' || *p == '\t')
                *p = ' ';
        }

        CssRulesResult parsed = css_rules_parse(len, style->normalizedCSS);
        if (DBJ_RESULT_IS_FATAL(parsed))
        {
            DBJ_FATAL_LOG("Out of memory: applyStyles: css_rules_parse failed: %s", parsed.err.message);
            exit(1);
        }

        /* stylenodes runs last stylesheet first, so each one's rules go in front
           of those already there: CSOM ends up in page order. */
        css_rule_list rules = parsed.ok.my_value;
        if (rules.last)
        {
            rules.last->next = tab->CSOM;
            tab->CSOM = rules.first;
        }
    }
    if (!css_rules_match(tab->DOM, tab->CSOM))
    {
        DBJ_FATAL_LOG("Out of memory: applyStyles: css_rules_match failed");
        exit(1);
    }
    parseCSS(tab->DOM);
}

void createDOM(const char *source, Tab *tab, const atomic_bool *cancelled)
{
    if (!source || (cancelled && atomic_load(cancelled)))
        return;

    DomResult result = dom_parse(strlen(source), source);
    if (DBJ_RESULT_IS_ERR(result))
    {
        if (!cancelled || !atomic_load(cancelled))
            DBJ_ERR_LOG("createDOM: dom_parse failed: %s", result.err.message);

        char *page = errorPage(tab->src, result.err.message);
        if (!page)
            return;
        defer { DBJ_FREE(page); }
        createDOM(page, tab, cancelled);
        return;
    }

    tab->DOM = result.ok.my_value;

    if (!collectResources(tab, tab->DOM, cancelled))
    {
        if (!cancelled || !atomic_load(cancelled))
            DBJ_ERR_LOG("createDOM: failed to collect resources");
        freePage(tab);
        return;
    }

    applyStyles(tab, cancelled);
    if (!cancelled || !atomic_load(cancelled))
        buildLayout(tab);
}
