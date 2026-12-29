#pragma once

/* The tagged union that architecture/feasible/application/html_element/html_element.md's
   migration moves every tag->name dispatch chain onto. */

#include <dbj_result.h>
#include <dbj_str.h>
#include <SDL2/SDL.h>

/* 16 bytes, enough for the longest name in html_element.c's table plus a NUL and slack. */
DEFINE_DBJSTR_TYPE(HtmlTagName, 16)
static_assert(sizeof("blockquote") <= sizeof(((HtmlTagName *)0)->data),
              "a tag name longer than 16 for HtmlTagName, turned up -- widen it");

/* Builds an HtmlTagName from a string literal at the call site, zero-padded and NUL-terminated. */
#define HTML_TAG_NAME_LITERAL(s_) ((HtmlTagName){.size_ = 16, .data = "" s_ ""})

/* One value per tag name special-cased anywhere in the pipeline, plus UNKNOWN; no switch on this enum may ever have a default case. */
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
    /* Void elements that exist solely so html_element_is_void() below can switch on them. */
    HTML_ELEMENT_META,
    HTML_ELEMENT_AREA,
    HTML_ELEMENT_BASE,
    HTML_ELEMENT_COL,
    HTML_ELEMENT_EMBED,
    HTML_ELEMENT_SOURCE,
    HTML_ELEMENT_TRACK,
    HTML_ELEMENT_WBR,
    HTML_ELEMENT_PARAM,
} html_element_enum;

static_assert(sizeof(html_element_enum) == sizeof(unsigned short),
              "html_element_enum's underlying size changed -- "
              "architecture/feasible/application/html_element/html_element.md assumes unsigned short");

/* The pixel size of an img whose picture could not be loaded. */
constexpr int picture_failed = -1;

/* kind plus a payload arm only for kinds that carry data beyond their identity: img, svg, canvas, details. */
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

/* A union arm that grows past this budget is a build break, not something found later by measuring. */
static_assert(sizeof(html_element) <= 32,
              "html_element grew past its budget -- "
              "rethink before adding another union arm "
              "(see architecture/feasible/application/html_element/html_element.md)");

DBJ_MAKERESULT_DECL(HtmlElement, html_element);
typedef HtmlElementResult html_element_result; /* OK: r.ok.my_value. ERR: r.err.{code,location,message} */

/* Is kind one of HTML's void elements -- no closing tag, no children, ever? */
[[nodiscard]] bool html_element_is_void(html_element_enum kind);

/* The one place a tag name is mapped to its html_element_enum. */
[[nodiscard]] html_element_result html_element_from_name(const char *name);
