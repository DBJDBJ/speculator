#include "html/html_element.h"

#include <strings.h> /* strcasecmp */

typedef struct HtmlElementNameEnum
{
    HtmlTagName     name;
    html_element_enum enum_;
} HtmlElementNameEnum;

static const HtmlElementNameEnum htmlElementNames[] = {
    {HTML_TAG_NAME_LITERAL("a"), HTML_ELEMENT_A},
    {HTML_TAG_NAME_LITERAL("head"), HTML_ELEMENT_HEAD},
    {HTML_TAG_NAME_LITERAL("style"), HTML_ELEMENT_STYLE},
    {HTML_TAG_NAME_LITERAL("script"), HTML_ELEMENT_SCRIPT},
    {HTML_TAG_NAME_LITERAL("h1"), HTML_ELEMENT_H1},
    {HTML_TAG_NAME_LITERAL("h2"), HTML_ELEMENT_H2},
    {HTML_TAG_NAME_LITERAL("h3"), HTML_ELEMENT_H3},
    {HTML_TAG_NAME_LITERAL("h4"), HTML_ELEMENT_H4},
    {HTML_TAG_NAME_LITERAL("h5"), HTML_ELEMENT_H5},
    {HTML_TAG_NAME_LITERAL("h6"), HTML_ELEMENT_H6},
    {HTML_TAG_NAME_LITERAL("b"), HTML_ELEMENT_B},
    {HTML_TAG_NAME_LITERAL("strong"), HTML_ELEMENT_STRONG},
    {HTML_TAG_NAME_LITERAL("p"), HTML_ELEMENT_P},
    {HTML_TAG_NAME_LITERAL("button"), HTML_ELEMENT_BUTTON},
    {HTML_TAG_NAME_LITERAL("span"), HTML_ELEMENT_SPAN},
    {HTML_TAG_NAME_LITERAL("i"), HTML_ELEMENT_I},
    {HTML_TAG_NAME_LITERAL("em"), HTML_ELEMENT_EM},
    {HTML_TAG_NAME_LITERAL("u"), HTML_ELEMENT_U},
    {HTML_TAG_NAME_LITERAL("tr"), HTML_ELEMENT_TR},
    {HTML_TAG_NAME_LITERAL("ul"), HTML_ELEMENT_UL},
    {HTML_TAG_NAME_LITERAL("ol"), HTML_ELEMENT_OL},
    {HTML_TAG_NAME_LITERAL("li"), HTML_ELEMENT_LI},
    {HTML_TAG_NAME_LITERAL("hr"), HTML_ELEMENT_HR},
    {HTML_TAG_NAME_LITERAL("small"), HTML_ELEMENT_SMALL},
    {HTML_TAG_NAME_LITERAL("input"), HTML_ELEMENT_INPUT},
    {HTML_TAG_NAME_LITERAL("select"), HTML_ELEMENT_SELECT},
    {HTML_TAG_NAME_LITERAL("textarea"), HTML_ELEMENT_TEXTAREA},
    {HTML_TAG_NAME_LITERAL("label"), HTML_ELEMENT_LABEL},
    {HTML_TAG_NAME_LITERAL("blockquote"), HTML_ELEMENT_BLOCKQUOTE},
    {HTML_TAG_NAME_LITERAL("pre"), HTML_ELEMENT_PRE},
    {HTML_TAG_NAME_LITERAL("code"), HTML_ELEMENT_CODE},
    {HTML_TAG_NAME_LITERAL("details"), HTML_ELEMENT_DETAILS},
    {HTML_TAG_NAME_LITERAL("summary"), HTML_ELEMENT_SUMMARY},
    {HTML_TAG_NAME_LITERAL("img"), HTML_ELEMENT_IMG},
    {HTML_TAG_NAME_LITERAL("svg"), HTML_ELEMENT_SVG},
    {HTML_TAG_NAME_LITERAL("canvas"), HTML_ELEMENT_CANVAS},
    {HTML_TAG_NAME_LITERAL("iframe"), HTML_ELEMENT_IFRAME},
    {HTML_TAG_NAME_LITERAL("video"), HTML_ELEMENT_VIDEO},
    {HTML_TAG_NAME_LITERAL("audio"), HTML_ELEMENT_AUDIO},
    {HTML_TAG_NAME_LITERAL("link"), HTML_ELEMENT_LINK},
    {HTML_TAG_NAME_LITERAL("html"), HTML_ELEMENT_HTML},
    {HTML_TAG_NAME_LITERAL("body"), HTML_ELEMENT_BODY},
    {HTML_TAG_NAME_LITERAL("title"), HTML_ELEMENT_TITLE},
    {HTML_TAG_NAME_LITERAL("br"), HTML_ELEMENT_BR},
    {HTML_TAG_NAME_LITERAL("!doctype"), HTML_ELEMENT_DOCTYPE},
};

constexpr static size_t HTML_ELEMENT_NAMES_SIZE = sizeof(htmlElementNames) / sizeof(htmlElementNames[0]); 

static_assert( HTML_ELEMENT_NAMES_SIZE > 1) ;

html_element_result html_element_from_name(const char *name)
{
    if (!name)
        return DBJ_RESULT_ERR(HtmlElement, DBJ_ERR_USER, __func__, "name is NULL");

    for (size_t idx = 0; idx < HTML_ELEMENT_NAMES_SIZE ; ++idx)
        if (!strcasecmp(name, DBJ_CSTR(htmlElementNames[idx].name)))
            return DBJ_RESULT_OK(HtmlElement, (html_element){.enum_ = htmlElementNames[idx].enum_});

    return DBJ_RESULT_OK(HtmlElement, (html_element){.enum_ = HTML_ELEMENT_UNKNOWN});
}
