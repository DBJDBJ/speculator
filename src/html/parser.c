#include "html/parser.h"
#include "html/dom_node.h"
#include "css/parser.h"
#include "css/selectors.h"
#include "css/system_fonts.h"
#include "browser/tabs.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdlib.h>
#include <string.h>

void free_page(tab_t *tab)
{
    free_layout(tab->layoutAllocations);
    tab->layoutAllocations = nullptr;
    tab->LAYOUT = nullptr;
    tab->hoveredLink = nullptr;
    tab->hoveredDetails = nullptr;

    dom_free(tab->DOM);
    tab->DOM = nullptr;
    DBJ_FREE(tab->source); /* after the DOM, which points into it */
    tab->source = nullptr;
    css_rules_free(tab->CSOM);
    tab->CSOM = nullptr;
    css_media_free(tab->media);
    tab->media = nullptr;
    css_font_face_free(tab->fontFaces);
    tab->fontFaces = nullptr;
    while (tab->stylenodes)
    {
        css_style_node *style = tab->stylenodes;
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
   allocator the text originally came from (fetch_url_sync's result, used below, is
   DBJ_MALLOC'd: a different allocator that must not reach dom_free's plain free()).
   Does nothing (and succeeds) if text is nullptr, e.g. a failed fetch. */
[[nodiscard]] static bool attach_text_child(dom_node *parent, const char *text)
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

/* <link rel=stylesheet>: fetches "href" synchronously and attaches the fetched CSS
   as a text child, same shape as a <style> tag's own parsed text child, so
   apply_styles() below and serialize.c's reserialization can treat both alike.
   <style>: no fetch, just records a css_style_node pointing at the tag that dom_parse()
   already gave a text child to. Any other tag: not a stylesheet, nothing to do.
   Speculator never executes scripts, so unlike a scripting browser it does NOT skip
   a stylesheet found inside <noscript> -- that content is exactly what should apply.
   An "alternate" stylesheet is still skipped: it only applies if the user picks it. */
[[nodiscard]] static bool collect_stylesheet(tab_t *tab, dom_node *tag, const atomic_bool *cancelled)
{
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

                ResolvedUrlPtrResult resolved = resolve_url(tab->src, hrefText);
                if (DBJ_RESULT_IS_FATAL(resolved))
                {
                    DBJ_FATAL_LOG("Out of memory: collect_stylesheet: resolve_url failed: %s", resolved.err.message);
                    exit(1);
                }
                if (DBJ_RESULT_IS_OK(resolved))
                    url = resolved.ok.my_value;
                else
                    DBJ_WARN_LOG("collect_stylesheet: resolve_url failed: %s", resolved.err.message);
            }
        }

        char *fetched = url ? fetch_url_sync(url, cancelled) : nullptr;
        defer { DBJ_FREE(fetched); }
        if (!attach_text_child(tag, fetched))
            return false;
    }
    else if (tag->element.html.enum_ != HTML_ELEMENT_STYLE)
    {
        return true;
    }

    css_style_node *style = DBJ_CALLOC(1, sizeof(*style));
    if (!style)
        return false;
    style->node = tag;
    style->next = tab->stylenodes;
    tab->stylenodes = style;
    return true;
}

/* dom_raw() gives a <title> at most one child, a single text node holding
   everything between its open and close tag -- no embedded markup is possible,
   so unlike a general child walk this needs no DOM_ELEMENT/DOM_TEXT check.
   A missing or empty title is treated as a failure, same as the inherited
   behavior this replaces: a page whose title can't be rendered doesn't load. */

/* true if font has a glyph for every codepoint in text (UTF-8); caller already
   holds dbj_ttf_lock(). A title in a script the chrome font's one matched file
   doesn't cover (Cyrillic, CJK, ...) would otherwise render as tofu boxes in the
   tab strip -- real browsers fall back to a system font for exactly this case. */
[[nodiscard]] static bool font_covers_text(TTF_Font *font, const char *text)
{
    const unsigned char *scan = (const unsigned char *)text;
    while (*scan)
    {
        Uint32 codepoint = *scan;
        int length = 1;
        if ((*scan & 0xE0) == 0xC0) { codepoint = *scan & 0x1F; length = 2; }
        else if ((*scan & 0xF0) == 0xE0) { codepoint = *scan & 0x0F; length = 3; }
        else if ((*scan & 0xF8) == 0xF0) { codepoint = *scan & 0x07; length = 4; }

        for (int index = 1; index < length; index++)
        {
            if ((scan[index] & 0xC0) != 0x80)
            {
                codepoint = scan[0]; /* truncated/invalid sequence: treat lead byte alone */
                length = 1;
                break;
            }
            codepoint = (codepoint << 6) | (scan[index] & 0x3F);
        }

        if (codepoint >= 0x20 && !TTF_GlyphIsProvided32(font, codepoint))
            return false;

        scan += length;
    }
    return true;
}

[[nodiscard]] static bool update_title(tab_t *tab, dom_node *titleTag)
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
    TTF_Font *font = chrome_font_path[0] ? TTF_OpenFont(chrome_font_path, BORDER_ICON_H + 1) : nullptr;
    dbj_ttf_unlock();
    if (!font)
        return false;
    defer { dbj_ttf_lock(); TTF_CloseFont(font); dbj_ttf_unlock(); }

    dbj_ttf_lock();
    bool covered = font_covers_text(font, text);
    dbj_ttf_unlock();

    TTF_Font *fallback = nullptr;
    if (!covered)
    {
        char path[256];
        if (system_generic_font_path("sans-serif", path, sizeof path))
        {
            dbj_ttf_lock();
            fallback = TTF_OpenFont(path, BORDER_ICON_H + 1);
            dbj_ttf_unlock();
        }
    }
    defer { if (fallback) { dbj_ttf_lock(); TTF_CloseFont(fallback); dbj_ttf_unlock(); } }

    dbj_ttf_lock();
    SDL_Surface *title = TTF_RenderUTF8_Blended(fallback ? fallback : font, text,
                                                 (SDL_Color){255, 255, 255, 255});
    dbj_ttf_unlock();
    if (!title)
        return false;

    SDL_FreeSurface(tab->titleSurface);
    tab->titleSurface = title;
    return true;
}

/* The old buildDOM() did this same work -- fetching stylesheets,
   rendering the title -- tag by tag as it tokenized, since
   token and tree were built together. dom_parse() builds the whole tree in one
   strict pass with no such hook, so this is a second pass straight after,
   visiting every element in the same document order collect_stylesheet's
   css_style_node-prepending relied on. Exhaustive over html_element_enum, not a
   default: a new kind this should special-case, or shouldn't, is a build
   decision -Wswitch-enum catches, not a silent no-op. */
[[nodiscard]] static bool collect_resources(tab_t *tab, dom_node *root, const atomic_bool *cancelled)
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
            if (!collect_stylesheet(tab, node, cancelled))
                return false;
            break;
        case HTML_ELEMENT_IMG: /* arrives once the page is shown, src/browser/pictures.c */
            if (!dom_attr_find(node->element.attrs, "src")) /* or never */
                node->element.html.img.pixelWidth = node->element.html.img.pixelHeight = picture_failed;
            break;
        case HTML_ELEMENT_TITLE:
            if (!update_title(tab, node))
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
        case HTML_ELEMENT_DETAILS:
        case HTML_ELEMENT_SUMMARY:
        case HTML_ELEMENT_SVG: /* drawn when it is painted, src/renderer/layout.c */
        case HTML_ELEMENT_CANVAS:
        case HTML_ELEMENT_IFRAME:
        case HTML_ELEMENT_VIDEO:
        case HTML_ELEMENT_AUDIO:
        case HTML_ELEMENT_HTML:
        case HTML_ELEMENT_BODY:
        case HTML_ELEMENT_BR:
        case HTML_ELEMENT_DOCTYPE:
        case HTML_ELEMENT_META:
        case HTML_ELEMENT_AREA:
        case HTML_ELEMENT_BASE:
        case HTML_ELEMENT_COL:
        case HTML_ELEMENT_EMBED:
        case HTML_ELEMENT_SOURCE:
        case HTML_ELEMENT_TRACK:
        case HTML_ELEMENT_WBR:
        case HTML_ELEMENT_PARAM:
            break;
        }
    }
    return true;
}

/* Overwrites every CSS comment with spaces, so nothing after this sees one.
   A comment mark inside a quoted string is text; a string ends at its line's end. */
static void blank_comments(char *css)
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

/* True if the condition of an @media block changed. */
static bool update_media(tab_t *tab)
{
    tab->fittedWidth = WINDOW_W;
    tab->fittedHeight = WINDOW_H;
    return css_media_update(tab->media, tab->fittedWidth, tab->fittedHeight - 2 * BORDER_HEIGHT);
}

static void match_styles(tab_t *tab)
{
    if (!css_rules_match(tab->DOM, tab->CSOM))
    {
        DBJ_FATAL_LOG("Out of memory: match_styles: css_rules_match failed");
        exit(1);
    }
    tab->fontCache.fontFaces = tab->fontFaces;
    parse_css(tab->DOM, &tab->fontCache);
}

static void apply_styles(tab_t *tab, const atomic_bool *cancelled)
{
    for (css_style_node *style = tab->stylenodes; style; style = style->next)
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
        blank_comments(style->normalizedCSS);
        for (char *p = style->normalizedCSS; *p; p++)
        {
            if (*p == '\n' || *p == '\r' || *p == '\t')
                *p = ' ';
        }

        const dom_attr *media = dom_attr_find(style->node->element.attrs, "media");
        css_rules_result parsed = css_rules_parse(len, style->normalizedCSS, media ? media->value : slice_make(0, ""));
        if (DBJ_RESULT_IS_FATAL(parsed))
        {
            DBJ_FATAL_LOG("Out of memory: apply_styles: css_rules_parse failed: %s", parsed.err.message);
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
        if (rules.media.last)
        {
            rules.media.last->next = tab->media;
            tab->media = rules.media.first;
        }
        if (rules.fontFaces.last)
        {
            rules.fontFaces.last->next = tab->fontFaces;
            tab->fontFaces = rules.fontFaces.first;
        }
    }
    update_media(tab);
    match_styles(tab);
}

/* css_styles and lays out tab's whole page again: for when something that changes a style
   decision -- a resize that flips an @media condition, an @font-face file arriving --
   needs every element re-evaluated, not just relaid-out. */
void restyle_page(tab_t *tab)
{
    /* The layout tree goes first: it points at what is cleared. */
    free_layout(tab->layoutAllocations);
    tab->layoutAllocations = nullptr;
    dom_clear_styles(tab->DOM);
    match_styles(tab);
    drop_stale_texts(tab->DOM);
    build_layout(tab);
}

void fit_page(tab_t *tab)
{
    if (tab->fittedWidth == WINDOW_W && tab->fittedHeight == WINDOW_H)
        return;
    if (!update_media(tab))
    {
        layout_page(tab);
        return;
    }
    restyle_page(tab);
}

void create_dom(char *source, tab_t *tab, const atomic_bool *cancelled)
{
    DBJ_FREE(tab->source);
    tab->source = source;
    if (!source || (cancelled && atomic_load(cancelled)))
        return;

    DomResult result = dom_parse(strlen(source), source);
    if (DBJ_RESULT_IS_ERR(result))
    {
        if (!cancelled || !atomic_load(cancelled))
            DBJ_ERR_LOG("create_dom: dom_parse failed: %s", result.err.message);

        char *page = error_page(tab->src, result.err.message);
        if (page)
            create_dom(page, tab, cancelled);
        return;
    }

    tab->DOM = result.ok.my_value;

    if (!collect_resources(tab, tab->DOM, cancelled))
    {
        if (!cancelled || !atomic_load(cancelled))
            DBJ_ERR_LOG("create_dom: failed to collect resources");
        free_page(tab);
        return;
    }

    apply_styles(tab, cancelled);
    if (!cancelled || !atomic_load(cancelled))
        build_layout(tab);
}
