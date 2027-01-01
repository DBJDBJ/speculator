#include "html/html_element.h"

#include <strings.h> /* strcasecmp */

typedef struct html_element_name_enum
{
    dbj_str_view      name;
    html_element_enum enum_;
} html_element_name_enum;

static const html_element_name_enum html_element_names[] = {
    {DBJ_SS_INIT("a"), HTML_ELEMENT_A},
    {DBJ_SS_INIT("head"), HTML_ELEMENT_HEAD},
    {DBJ_SS_INIT("style"), HTML_ELEMENT_STYLE},
    {DBJ_SS_INIT("script"), HTML_ELEMENT_SCRIPT},
    {DBJ_SS_INIT("h1"), HTML_ELEMENT_H1},
    {DBJ_SS_INIT("h2"), HTML_ELEMENT_H2},
    {DBJ_SS_INIT("h3"), HTML_ELEMENT_H3},
    {DBJ_SS_INIT("h4"), HTML_ELEMENT_H4},
    {DBJ_SS_INIT("h5"), HTML_ELEMENT_H5},
    {DBJ_SS_INIT("h6"), HTML_ELEMENT_H6},
    {DBJ_SS_INIT("b"), HTML_ELEMENT_B},
    {DBJ_SS_INIT("strong"), HTML_ELEMENT_STRONG},
    {DBJ_SS_INIT("p"), HTML_ELEMENT_P},
    {DBJ_SS_INIT("button"), HTML_ELEMENT_BUTTON},
    {DBJ_SS_INIT("span"), HTML_ELEMENT_SPAN},
    {DBJ_SS_INIT("i"), HTML_ELEMENT_I},
    {DBJ_SS_INIT("em"), HTML_ELEMENT_EM},
    {DBJ_SS_INIT("u"), HTML_ELEMENT_U},
    {DBJ_SS_INIT("tr"), HTML_ELEMENT_TR},
    {DBJ_SS_INIT("ul"), HTML_ELEMENT_UL},
    {DBJ_SS_INIT("ol"), HTML_ELEMENT_OL},
    {DBJ_SS_INIT("li"), HTML_ELEMENT_LI},
    {DBJ_SS_INIT("hr"), HTML_ELEMENT_HR},
    {DBJ_SS_INIT("small"), HTML_ELEMENT_SMALL},
    {DBJ_SS_INIT("input"), HTML_ELEMENT_INPUT},
    {DBJ_SS_INIT("select"), HTML_ELEMENT_SELECT},
    {DBJ_SS_INIT("textarea"), HTML_ELEMENT_TEXTAREA},
    {DBJ_SS_INIT("label"), HTML_ELEMENT_LABEL},
    {DBJ_SS_INIT("blockquote"), HTML_ELEMENT_BLOCKQUOTE},
    {DBJ_SS_INIT("pre"), HTML_ELEMENT_PRE},
    {DBJ_SS_INIT("code"), HTML_ELEMENT_CODE},
    {DBJ_SS_INIT("details"), HTML_ELEMENT_DETAILS},
    {DBJ_SS_INIT("summary"), HTML_ELEMENT_SUMMARY},
    {DBJ_SS_INIT("img"), HTML_ELEMENT_IMG},
    {DBJ_SS_INIT("svg"), HTML_ELEMENT_SVG},
    {DBJ_SS_INIT("canvas"), HTML_ELEMENT_CANVAS},
    {DBJ_SS_INIT("iframe"), HTML_ELEMENT_IFRAME},
    {DBJ_SS_INIT("video"), HTML_ELEMENT_VIDEO},
    {DBJ_SS_INIT("audio"), HTML_ELEMENT_AUDIO},
    {DBJ_SS_INIT("link"), HTML_ELEMENT_LINK},
    {DBJ_SS_INIT("html"), HTML_ELEMENT_HTML},
    {DBJ_SS_INIT("body"), HTML_ELEMENT_BODY},
    {DBJ_SS_INIT("title"), HTML_ELEMENT_TITLE},
    {DBJ_SS_INIT("br"), HTML_ELEMENT_BR},
    {DBJ_SS_INIT("!doctype"), HTML_ELEMENT_DOCTYPE},
    {DBJ_SS_INIT("meta"), HTML_ELEMENT_META},
    {DBJ_SS_INIT("area"), HTML_ELEMENT_AREA},
    {DBJ_SS_INIT("base"), HTML_ELEMENT_BASE},
    {DBJ_SS_INIT("col"), HTML_ELEMENT_COL},
    {DBJ_SS_INIT("embed"), HTML_ELEMENT_EMBED},
    {DBJ_SS_INIT("source"), HTML_ELEMENT_SOURCE},
    {DBJ_SS_INIT("track"), HTML_ELEMENT_TRACK},
    {DBJ_SS_INIT("wbr"), HTML_ELEMENT_WBR},
    {DBJ_SS_INIT("param"), HTML_ELEMENT_PARAM},
};

constexpr static size_t HTML_ELEMENT_NAMES_SIZE = sizeof(html_element_names) / sizeof(html_element_names[0]);

static_assert( HTML_ELEMENT_NAMES_SIZE > 1) ;

html_element_result html_element_from_name(const char *name)
{
    if (!name)
        return DBJ_RESULT_ERR(HtmlElement, DBJ_ERR_USER, __func__, "name is NULL");

    for (size_t idx = 0; idx < HTML_ELEMENT_NAMES_SIZE ; ++idx)
        if (!strcasecmp(name, html_element_names[idx].name.data))
            return DBJ_RESULT_OK(HtmlElement, (html_element){.enum_ = html_element_names[idx].enum_});

    return DBJ_RESULT_OK(HtmlElement, (html_element){.enum_ = HTML_ELEMENT_UNKNOWN});
}

/* See the declaration's comment in html_element.h for what "void" means here
   and why this switch, not a name-string check. */
bool html_element_is_void(html_element_enum kind)
{
    switch (kind)
    {
    case HTML_ELEMENT_HR:
    case HTML_ELEMENT_INPUT:
    case HTML_ELEMENT_IMG:
    case HTML_ELEMENT_LINK:
    case HTML_ELEMENT_BR:
    case HTML_ELEMENT_META:
    case HTML_ELEMENT_AREA:
    case HTML_ELEMENT_BASE:
    case HTML_ELEMENT_COL:
    case HTML_ELEMENT_EMBED:
    case HTML_ELEMENT_SOURCE:
    case HTML_ELEMENT_TRACK:
    case HTML_ELEMENT_WBR:
    case HTML_ELEMENT_PARAM:
        return true;
    case HTML_ELEMENT_UNKNOWN:
    case HTML_ELEMENT_A:
    case HTML_ELEMENT_HEAD:
    case HTML_ELEMENT_STYLE:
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
    case HTML_ELEMENT_SMALL:
    case HTML_ELEMENT_SELECT:
    case HTML_ELEMENT_TEXTAREA:
    case HTML_ELEMENT_LABEL:
    case HTML_ELEMENT_BLOCKQUOTE:
    case HTML_ELEMENT_PRE:
    case HTML_ELEMENT_CODE:
    case HTML_ELEMENT_DETAILS:
    case HTML_ELEMENT_SUMMARY:
    case HTML_ELEMENT_SVG:
    case HTML_ELEMENT_CANVAS:
    case HTML_ELEMENT_IFRAME:
    case HTML_ELEMENT_VIDEO:
    case HTML_ELEMENT_AUDIO:
    case HTML_ELEMENT_HTML:
    case HTML_ELEMENT_BODY:
    case HTML_ELEMENT_TITLE:
    case HTML_ELEMENT_DOCTYPE:
        return false;
    }
    __builtin_unreachable(); /* no fake return; the switch has no default */
}
