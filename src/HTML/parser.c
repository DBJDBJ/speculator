#include "HTML/parser.h"
#include "HTML/utils.h"
#include "browser/tabs.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include "HTML/tokenizer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <stdint.h>

/* A UTF-8 encoder for one codepoint: entities decode to Unicode, and
   every text surface in src/HTML/inline_layout.c is rendered with
   TTF_RenderUTF8_Blended, so this is the one encoding every decoded
   entity needs to land in. Returns the number of bytes written. */
static int encodeUtf8(uint32_t codepoint, char dest[static 4])
{
    if (codepoint < 0x80)
    {
        dest[0] = (char)codepoint;
        return 1;
    }
    if (codepoint < 0x800)
    {
        dest[0] = (char)(0xC0 | (codepoint >> 6));
        dest[1] = (char)(0x80 | (codepoint & 0x3F));
        return 2;
    }
    if (codepoint < 0x10000)
    {
        dest[0] = (char)(0xE0 | (codepoint >> 12));
        dest[1] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        dest[2] = (char)(0x80 | (codepoint & 0x3F));
        return 3;
    }
    dest[0] = (char)(0xF0 | (codepoint >> 18));
    dest[1] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
    dest[2] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
    dest[3] = (char)(0x80 | (codepoint & 0x3F));
    return 4;
}

/* The common named references plus decimal/hex numeric ones
   (&#NNN; / &#xHH;), decoded in place: every replacement is the same
   length or shorter than what it replaces (an entity is at least
   "&#0;", 4 bytes, and the longest UTF-8 encoding is 4 bytes; every
   named one here is longer than its single-byte replacement), so a
   read/write cursor pair over the same buffer never writes past what
   it has already read. An unrecognized or malformed "&...;" (no ';'
   within a generous entity-name length, or a name matching nothing
   below) is left exactly as written -- this is a decoder for the
   handful of entities real pages actually use, not a full HTML5
   named-character-reference table. */
static void decodeEntities(char *text)
{
    static const struct
    {
        const char *name;
        uint32_t codepoint;
    } named[] = {
        {"nbsp", 0xA0}, {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''},
    };
    constexpr size_t maxEntityLen = 32;

    char *dst = text;
    const char *src = text;
    while (*src)
    {
        if (*src != '&')
        {
            *dst++ = *src++;
            continue;
        }

        const char *semicolon = strchr(src, ';');
        if (!semicolon || (size_t)(semicolon - src) > maxEntityLen)
        {
            *dst++ = *src++;
            continue;
        }

        const char *name = src + 1;
        size_t nameLen = (size_t)(semicolon - name);
        uint32_t codepoint = 0;
        int matched = 0;

        if (nameLen >= 2 && name[0] == '#')
        {
            int isHex = name[1] == 'x' || name[1] == 'X';
            const char *digits = name + (isHex ? 2 : 1);
            size_t digitLen = nameLen - (isHex ? 2 : 1);
            char digitBuffer[16];
            if (digitLen > 0 && digitLen < sizeof digitBuffer)
            {
                memcpy(digitBuffer, digits, digitLen);
                digitBuffer[digitLen] = '\0';
                char *end = nullptr;
                unsigned long value = strtoul(digitBuffer, &end, isHex ? 16 : 10);
                if (*end == '\0')
                {
                    codepoint = (uint32_t)value;
                    matched = 1;
                }
            }
        }
        else
        {
            for (size_t index = 0; index < sizeof named / sizeof named[0]; index++)
            {
                if (strlen(named[index].name) == nameLen && !strncmp(name, named[index].name, nameLen))
                {
                    codepoint = named[index].codepoint;
                    matched = 1;
                    break;
                }
            }
        }

        if (!matched)
        {
            *dst++ = *src++;
            continue;
        }

        char encoded[4];
        int encodedLen = encodeUtf8(codepoint, encoded);
        memcpy(dst, encoded, encodedLen);
        dst += encodedLen;
        src = semicolon + 1;
    }
    *dst = '\0';
}

static void freeContentNodes(ContentNode *nodes, int ownsContent)
{
    while (nodes)
    {
        ContentNode *next = nodes->next;
        if (ownsContent)
            DBJ_FREE(nodes->content);
        DBJ_FREE(nodes);
        nodes = next;
    }
}

static void freeDOM(TagNode *node)
{
    while (node)
    {
        TagNode *next = node->next;
        freeDOM(node->child);
        freeText(node->text);
        freeContentNodes(node->classes, 1);
        freeContentNodes(node->styleContentNodes, 0);
        freeHashmap(node->attributes);
        SDL_FreeSurface(node->imageSurface);
        SDL_DestroyTexture(node->imageTexture);
        DBJ_FREE(node->name);
        DBJ_FREE(node->contentStorage);
        DBJ_FREE(node);
        node = next;
    }
}

void freePage(Tab *tab)
{
    freeLayout(tab->layoutAllocations);
    tab->layoutAllocations = nullptr;
    tab->LAYOUT = nullptr;
    tab->hoveredElement = nullptr;

    freeDOM(tab->DOM);
    tab->DOM = nullptr;
    freeCSS(tab->CSOM);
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

static void appendChild(TagNode *parent, TagNode *child)
{
    child->parent = parent;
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
    if (tag->element.enum_ == HTML_ELEMENT_LINK)
    {
        char *rel = getFromHashmap(tag->attributes, "rel");
        if (!rel || strcasecmp(rel, "stylesheet"))
            return 1;

        TagNode *text = DBJ_CALLOC(1, sizeof(*text));
        if (!text)
            return 0;

        char *href = getFromHashmap(tag->attributes, "href");
        char *url = nullptr;
        defer { DBJ_FREE(url); }
        if (href)
        {
            ResolvedUrlPtrResult resolved = resolveURL(tab->src, href);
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
        text->contentStorage = url ? fetchUrlSync(url, cancelled) : nullptr;
        text->content = text->contentStorage;
        tag->child = text;
    }
    else if (tag->element.enum_ != HTML_ELEMENT_STYLE)
    {
        return 1;
    }

    StyleNode *style = DBJ_CALLOC(1, sizeof(*style));
    if (!style)
        return 0;
    style->node = tag;
    style->next = tab->stylenodes;
    tab->stylenodes = style;
    return 1;
}

/* speculator.ini's render_images, off by default: fetches an <img>'s
   "src" and decodes it, both for its real pixel size (so style.c can
   size the placeholder box to it instead of the generic
   replaced-element default) and, now, to actually paint it --
   renderLayout() (src/renderer/layout.c) lazily turns the decoded
   imageSurface into imageTexture and blits it into that same box on
   first paint. Any failure along the way (no "src", resolveURL
   failing, the fetch failing, or the bytes not decoding as an image
   SDL_image recognizes) leaves imagePixelWidth/imagePixelHeight at
   their zero-init and imageSurface nullptr, which is style.c's signal
   to fall back to the placeholder size, and renderLayout's to paint
   nothing but the placeholder box. */
static void collectImageSize(Tab *tab, TagNode *tag, const atomic_bool *cancelled)
{
    if (!dbj_config.render_images || tag->element.enum_ != HTML_ELEMENT_IMG)
        return;

    char *src = getFromHashmap(tag->attributes, "src");
    if (!src)
        return;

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

    tag->imagePixelWidth = decoded->w;
    tag->imagePixelHeight = decoded->h;
    tag->imageSurface = decoded;
}

/* The raw "<svg ...>...</svg>" source text starting at or after
   *cursor, advanced past what it finds so the next call starts after
   it -- buildDOM visits <svg> tags in the same order they appear in
   the page source, so one forward-only cursor is all that is needed
   to tell repeated icons on one page apart. Returns a newly allocated
   copy (caller frees with DBJ_FREE), or nullptr once there is no
   further "<svg" in the remaining source. Matches the first "</svg>"
   after the opening tag: correct for icon-style markup (the only kind
   this is for), not a general nested-<svg> XML parser. Working from
   the original source text, rather than re-serializing the parsed
   TagNode tree, sidesteps every self-closing child tag inside it
   (<path/>, <circle/>, ...) -- buildDOM has no general notion of a
   self-closing tag, so a reconstruction from the parsed tree would
   nest every sibling after the first self-closing child underneath
   it instead of beside it. */
static char *extractNextInlineSvgSource(const char **cursor)
{
    const char *start = strcasestr(*cursor, "<svg");
    if (!start)
        return nullptr;

    const char *closeTag = strcasestr(start, "</svg>");
    if (!closeTag)
        return nullptr;

    const char *end = closeTag + strlen("</svg>");
    *cursor = end;
    return DBJ_STRNDUP(start, (size_t)(end - start));
}

/* speculator.ini's render_images, same flag collectImageSize checks:
   an inline <svg>'s own markup, unlike an <img>'s fetched "src", is
   already sitting right there in the page source -- extractNextInlineSvgSource()
   pulls out its original text (self-closing children and all) and
   SDL_image's bundled nanosvg decoder rasterizes it directly, no
   network fetch involved. svg's box size itself (uid 29,
   architecture/feasible/supported_markup/supported_markup.md) already comes from the
   element's own width/height attributes regardless of this flag; this
   only decides whether that box also gets real content painted into
   it, the same renderLayout()-side lazy texture conversion as
   collectImageSize's img. */
static void collectInlineSvgContent(TagNode *tag, const char **svgCursor)
{
    if (!dbj_config.render_images || tag->element.enum_ != HTML_ELEMENT_SVG)
        return;

    char *svgSource = extractNextInlineSvgSource(svgCursor);
    if (!svgSource)
        return;
    defer { DBJ_FREE(svgSource); }

    SDL_RWops *stream = SDL_RWFromConstMem(svgSource, (int)strlen(svgSource));
    if (!stream)
        return;

    SDL_Surface *decoded = IMG_Load_RW(stream, 1);
    if (!decoded)
        return;

    tag->imageSurface = decoded;
}

static int updateTitle(Tab *tab, TagNode *parent)
{
    if (!parent || parent->element.enum_ != HTML_ELEMENT_TITLE)
        return 1;

    if (!parent->child)
        return 0;

    dbj_ttf_lock();
    TTF_Font *font = TTF_OpenFont("assets/Poppins/Poppins-Regular.ttf", BORDER_ICON_H + 1);
    dbj_ttf_unlock();
    if (!font)
        return 0;
    defer { dbj_ttf_lock(); TTF_CloseFont(font); dbj_ttf_unlock(); }

    dbj_ttf_lock();
    SDL_Surface *title = TTF_RenderUTF8_Blended(font, parent->child->content,
                                               (SDL_Color){255, 255, 255, 255});
    dbj_ttf_unlock();
    if (!title)
        return 0;
    SDL_FreeSurface(tab->titleSurface);
    tab->titleSurface = title;
    return 1;
}

static TagNode *closingParent(TagNode *parent, const char *name)
{
    for (TagNode *node = parent; node; node = node->parent)
    {
        if (node->name && name && !strcmp(node->name, name))
            return node->parent;
    }
    return parent;
}

/* A synthetic ancestor (html/head/body) buildDOM inserts below when
   the source has none -- e.g. a page that starts straight with
   <title> or <p>, with no wrapping <html>. Same shape and ownership
   as a real parsed tag (name heap-allocated, freed by freeDOM), just
   never backed by a token, so unlike a real tag it never goes through
   collectStylesheet/collectImageSize/collectInlineSvgContent. */
static TagNode *makeSyntheticTag(const char *name, HtmlElementEnum kind)
{
    TagNode *tag = DBJ_CALLOC(1, sizeof(*tag));
    if (!tag)
        return nullptr;
    tag->name = DBJ_STRDUP(name);
    tag->element.enum_ = kind;
    return tag;
}

static int buildDOM(Tab *tab, ItemNode *tokens, const char *source, const atomic_bool *cancelled)
{
    TagNode *parent = nullptr;
    /* Built lazily, the first time real content shows up with no
       enclosing <html>: head content (title, style, script, link)
       before that point goes under syntheticHead; the first tag that
       isn't switches to syntheticBody, which then holds everything
       else. A document that already opens with <!doctype>, <html>,
       <head> or <body> is untouched -- these three stay nullptr. */
    TagNode *syntheticHtml = nullptr;
    TagNode *syntheticHead = nullptr;
    TagNode *syntheticBody = nullptr;
    const char *svgCursor = source;
    for (ItemNode *token = tokens; token; token = token->next)
    {
        if (cancelled && atomic_load(cancelled))
            return 0;

        TagNode *tag = DBJ_CALLOC(1, sizeof(*tag));
        if (!tag)
            return 0;

        tag->isText = token->isText;
        tag->isClosing = token->isClosing;
        tag->contentStorage = token->content;
        token->content = nullptr;
        tag->content = tag->contentStorage;
        parseTag(tag);
        if (tag->isText)
            decodeEntities(tag->content);
        if (tag->name)
        {
            Html_element_return_t elementResult = htmlElementFromName(tag->name);
            if (DBJ_RESULT_IS_OK(elementResult))
                tag->element = elementResult.ok.my_value;
        }

        int isWrapperTag = tag->element.enum_ == HTML_ELEMENT_HTML || tag->element.enum_ == HTML_ELEMENT_HEAD ||
                            tag->element.enum_ == HTML_ELEMENT_BODY || tag->element.enum_ == HTML_ELEMENT_DOCTYPE;
        if (!isWrapperTag && !tag->isText && !tag->isClosing &&
            (!tab->DOM || parent == syntheticHead || parent == syntheticBody))
        {
            if (!syntheticHtml)
            {
                syntheticHtml = makeSyntheticTag("html", HTML_ELEMENT_HTML);
                if (!syntheticHtml)
                    return 0;
                tab->DOM = syntheticHtml;
            }

            int isHeadContent = tag->element.enum_ == HTML_ELEMENT_TITLE || tag->element.enum_ == HTML_ELEMENT_STYLE ||
                                 tag->element.enum_ == HTML_ELEMENT_SCRIPT || tag->element.enum_ == HTML_ELEMENT_LINK;
            if (isHeadContent && !syntheticBody)
            {
                if (!syntheticHead)
                {
                    syntheticHead = makeSyntheticTag("head", HTML_ELEMENT_HEAD);
                    if (!syntheticHead)
                        return 0;
                    appendChild(syntheticHtml, syntheticHead);
                }
                parent = syntheticHead;
            }
            else
            {
                if (!syntheticBody)
                {
                    syntheticBody = makeSyntheticTag("body", HTML_ELEMENT_BODY);
                    if (!syntheticBody)
                        return 0;
                    appendChild(syntheticHtml, syntheticBody);
                }
                parent = syntheticBody;
            }
        }

        if (!tab->DOM)
        {
            tab->DOM = tag;
            parent = tag;
            continue;
        }

        if (!tag->isClosing)
        {
            if (parent)
                appendChild(parent, tag);
            else
            {
                TagNode *last = tab->DOM;
                while (last->next)
                    last = last->next;
                last->next = tag;
                tag->prev = last;
            }
            if (tag->isText)
                continue;
            parent = tag;
            if (!collectStylesheet(tab, tag, cancelled))
                return 0;
            collectImageSize(tab, tag, cancelled);
            collectInlineSvgContent(tag, &svgCursor);
        }

        if (tag->isClosing || DBJ_IS_VOID_TAG(tag->name))
        {
            int titleReady = updateTitle(tab, parent);
            parent = closingParent(parent, tag->name);
            if (tag->isClosing)
                freeDOM(tag);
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

        style->normalizedCSS = DBJ_STRDUP(style->node->child->content);
        if (!style->normalizedCSS)
            continue;
        for (char *p = style->normalizedCSS; *p; p++)
        {
            if (*p == '\n' || *p == '\r' || *p == '\t')
                *p = ' ';
        }

        CSSBlockNodePtrResult rulesResult = parseFromStyle(style->normalizedCSS);
        if (DBJ_RESULT_IS_FATAL(rulesResult))
        {
            DBJ_FATAL_LOG("Out of memory: applyStyles: parseFromStyle failed: %s", rulesResult.err.message);
            exit(1);
        }
        if (DBJ_RESULT_IS_ERR(rulesResult))
        {
            DBJ_WARN_LOG("applyStyles: parseFromStyle failed: %s", rulesResult.err.message);
            continue;
        }
        CSSBlockNode *rules = rulesResult.ok.my_value;
        defer { freeCSS(rules); }
        tab->CSOM = insertToCSS(tab->CSOM, rules);
    }
    applyCSOMtoDOM(tab->DOM, tab->CSOM);
    parseCSS(tab->DOM);
}

void createDOM(const char *source, Tab *tab, const atomic_bool *cancelled)
{
    if (!source || (cancelled && atomic_load(cancelled)))
        return;

    ItemNodePtrResult tokensResult = tokenizeHTML(source);
    if (DBJ_RESULT_IS_FATAL(tokensResult))
    {
        DBJ_FATAL_LOG("Out of memory: createDOM: tokenizeHTML failed: %s", tokensResult.err.message);
        exit(1);
    }

    ItemNode *tokens = tokensResult.ok.my_value;
    defer { freeTokens(tokens); }
    int built = buildDOM(tab, tokens, source, cancelled);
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
