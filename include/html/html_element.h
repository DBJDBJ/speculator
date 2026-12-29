#pragma once

/* Roadmap step 1 of architecture/feasible/application/html_element/html_element.md: the tagged
   union that step 3 onward migrates every tag->name dispatch chain
   (CSS/style.c, CSS/selectors.c, CSS/parser.c, html/layout.c,
   html/serialize.c, html/parser.c, renderer/page.c, browser/events.c)
   onto. Unused by anything else yet -- this header and html_element.c
   compile standalone; nothing under src/ constructs or switches on an
   html_element until a later step wires it in. */

#include <dbj_result.h>
#include <dbj_str.h>
#include <SDL2/SDL.h>
#include <string.h> /* strcmp, DBJ_IS_VOID_TAG */

/* Longest name in html_element.c's name table is "blockquote", 10
   bytes. 8 (textarea's and !doctype's own length, with no room left
   for the NUL dbj_str.h's own note -- "Length: it isn't stored, so
   you need strlen" -- relies on) isn't enough; 16 leaves a NUL and a
   few bytes of slack without reaching for custom-element-sized
   names, out of scope everywhere else in this codebase too. */
DEFINE_DBJSTR_TYPE(HtmlTagName, 16)
static_assert(sizeof("blockquote") <= sizeof(((HtmlTagName *)0)->data),
              "a tag name longer than HtmlTagName turned up -- widen it");

/* dbj_str.h's own str256_literal, sized for HtmlTagName: a tag name
   literal, zero-padded (and so already NUL-terminated) to fill the
   fixed buffer, built at the call site rather than through
   HtmlTagName_create (which demands a full-size source array -- fine
   for a runtime buffer, awkward for a 1-10 byte literal). size_ is
   set here for the same reason name##_create sets it: every
   HtmlTagName should carry its own capacity, this literal included. */
#define HTML_TAG_NAME_LITERAL(s_) ((HtmlTagName){.size_ = 16, .data = "" s_ ""})

/* One value per tag name any of the eight files above special-cases
   today (architecture/feasible/application/html_element/html_element.md's Context section),
   plus UNKNOWN for every tag that falls through to the same default
   block/flow styling already -- most tags. No default case is ever
   allowed in a switch on this enum: a kind nothing handles yet must
   be a build break (-Wswitch-enum), not a silent fallthrough. */
typedef enum : unsigned short
{
    HTML_ELEMENT_UNKNOWN = 0,
    HTML_ELEMENT_A,
    HTML_ELEMENT_HEAD,
    HTML_ELEMENT_STYLE,
    HTML_ELEMENT_SCRIPT,
    HTML_ELEMENT_H1,
    HTML_ELEMENT_H2,
    HTML_ELEMENT_H3,
    HTML_ELEMENT_H4,
    HTML_ELEMENT_H5,
    HTML_ELEMENT_H6,
    HTML_ELEMENT_B,
    HTML_ELEMENT_STRONG,
    HTML_ELEMENT_P,
    HTML_ELEMENT_BUTTON,
    HTML_ELEMENT_SPAN,
    HTML_ELEMENT_I,
    HTML_ELEMENT_EM,
    HTML_ELEMENT_U,
    HTML_ELEMENT_TR,
    HTML_ELEMENT_UL,
    HTML_ELEMENT_OL,
    HTML_ELEMENT_LI,
    HTML_ELEMENT_HR,
    HTML_ELEMENT_SMALL,
    HTML_ELEMENT_INPUT,
    HTML_ELEMENT_SELECT,
    HTML_ELEMENT_TEXTAREA,
    HTML_ELEMENT_LABEL,
    HTML_ELEMENT_BLOCKQUOTE,
    HTML_ELEMENT_PRE,
    HTML_ELEMENT_CODE,
    HTML_ELEMENT_DETAILS,
    HTML_ELEMENT_SUMMARY,
    HTML_ELEMENT_IMG,
    HTML_ELEMENT_SVG,
    HTML_ELEMENT_CANVAS,
    HTML_ELEMENT_IFRAME,
    HTML_ELEMENT_VIDEO,
    HTML_ELEMENT_AUDIO,
    HTML_ELEMENT_LINK,
    HTML_ELEMENT_HTML,
    HTML_ELEMENT_BODY,
    HTML_ELEMENT_TITLE,
    HTML_ELEMENT_BR,
    HTML_ELEMENT_DOCTYPE,
} html_element_enum;

static_assert(sizeof(html_element_enum) == sizeof(unsigned short),
              "html_element_enum's underlying size changed -- "
              "architecture/feasible/application/html_element/html_element.md assumes unsigned short");

/* The pixel size of an img whose picture could not be loaded. */
constexpr int picture_failed = -1;

/* kind plus a payload arm only for kinds that carry data beyond their
   identity: img (the real decoded content and pixel size, filled in when
   it arrives, src/browser/pictures.c), svg (its picture, drawn when it is first
   painted), canvas (its own width/height attributes) and details (whether a
   click changed it).
   Every other kind carries no payload -- UNKNOWN and the rest are pure
   identity. */
typedef struct html_element
{
    html_element_enum enum_;
    union
    {
        struct
        {
            int pixelWidth; /* 0 until it has arrived, then maybe picture_failed */
            int pixelHeight;
            SDL_Surface *surface;
            SDL_Texture *texture;
        } img;
        struct
        {
            int drawnWidth; /* the size texture was drawn at; 0 before the first time */
            int drawnHeight;
            SDL_Texture *texture;
        } svg;
        struct
        {
            int width;
            int height;
        } canvas;
        struct
        {
            bool toggled; /* clicked open or closed: the opposite of its open attribute */
        } details;
    };
} html_element;

/* A union arm that quietly grows past this budget is a build break
   here, not something found later by measuring -- see
   architecture/feasible/application/html_element/html_element.md's Architecture section. */
static_assert(sizeof(html_element) <= 32,
              "html_element grew past its budget -- "
              "rethink before adding another union arm "
              "(see architecture/feasible/application/html_element/html_element.md)");

DBJ_MAKERESULT_DECL(HtmlElement, html_element);
typedef HtmlElementResult html_element_result; /* OK: r.ok.my_value. ERR: r.err.{code,location,message} */

/* Is name (a tag name, e.g. from a dom_node's element.name, copied to a NUL-terminated
   buffer first since this takes a C string) one of HTML's void elements -- no closing
   tag, no children, ever? src/html/serialize.c is the one place this still matters: it
   decides whether to write a closing "</name>" when serializing a tag back out.
   This is still the name-string dispatch the rest of this file's migration replaced
   everywhere else (architecture/feasible/application/html_element/html_element.md's
   Context section calls this macro out by name as the one pre-existing taxonomy, and
   the one gap the migration didn't close): void-ness isn't yet a property looked up on
   html_element_enum the way everything else here is. Converting it to a
   switch (no default) over html_element_enum, so -Wswitch-enum catches a newly-added
   void element the switch doesn't list, is a natural next step, not done here. */
#define DBJ_IS_VOID_TAG(name_) \
    ((name_) && (!strcmp((name_), "br") || !strcmp((name_), "meta") || !strcmp((name_), "hr") || !strcmp((name_), "img") || !strcmp((name_), "link") || !strcmp((name_), "input") || !strcmp((name_), "area") || !strcmp((name_), "base") || !strcmp((name_), "col") || !strcmp((name_), "embed") || !strcmp((name_), "source") || !strcmp((name_), "track") || !strcmp((name_), "wbr") || !strcmp((name_), "param")) ? 1 : 0)

/* The one place a tag name is mapped to its html_element_enum -- every
   site this roadmap migrates switches on the resulting kind instead
   of repeating this mapping itself. Payload fields start zeroed;
   filling img/svg/canvas's payload is a later step, done where that
   data is already collected (src/html/parser.c). */
[[nodiscard]] html_element_result html_element_from_name(const char *name);
