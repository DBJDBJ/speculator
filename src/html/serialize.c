#include "html/utils.h"
#include "html/dom_node.h"
#include "browser/tabs.h"
#include "html/parser.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    char *data;
    size_t length;
    size_t capacity;
} HtmlBuffer;

static int appendHTML(HtmlBuffer *buffer, const char *text, size_t length)
{
    if (!text || length == 0)
        return 1;

    if (length > (size_t)-1 - buffer->length - 1)
        return 0;

    size_t required = buffer->length + length + 1;
    if (required > buffer->capacity)
    {
        size_t capacity = buffer->capacity ? buffer->capacity : 1024;
        while (capacity < required)
        {
            if (capacity > (size_t)-1 / 2)
            {
                capacity = required;
                break;
            }
            capacity *= 2;
        }

        char *data = DBJ_REALLOC(buffer->data, capacity);
        if (!data)
            return 0;
        buffer->data = data;
        buffer->capacity = capacity;
    }

    memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return 1;
}

static int appendHTMLString(HtmlBuffer *buffer, const char *text)
{
    return text ? appendHTML(buffer, text, strlen(text)) : 1;
}

/* dom_node names, attribute names/values and text content are slices into the
   page source: never NUL-terminated, so appendHTMLString (which strlen()s)
   isn't safe on them. appendHTML already takes an explicit length. */
static int appendSlice(HtmlBuffer *buffer, dbj_str_slice slice)
{
    return appendHTML(buffer, slice_ptr(slice), slice_len(slice));
}

static int appendTagStart(HtmlBuffer *buffer, const dom_node *tag)
{
    if (!appendHTMLString(buffer, "<") ||
        !appendSlice(buffer, tag->element.name))
        return 0;

    for (const dom_attr *attr = tag->element.attrs; attr; attr = attr->next)
    {
        if (!appendHTMLString(buffer, " ") ||
            !appendSlice(buffer, attr->name) ||
            !appendHTMLString(buffer, "=\"") ||
            !appendSlice(buffer, attr->value) ||
            !appendHTMLString(buffer, "\""))
            return 0;
    }

    return appendHTMLString(buffer, ">");
}

static int appendParsedStyles(HtmlBuffer *buffer, const StyleNode *styles)
{
    size_t count = 0;
    for (const StyleNode *node = styles; node; node = node->next)
        count++;

    const StyleNode **ordered = nullptr;
    if (count)
    {
        ordered = DBJ_MALLOC(count * sizeof(*ordered));
        if (!ordered)
            return 0;

        size_t i = 0;
        for (const StyleNode *node = styles; node; node = node->next)
            ordered[i++] = node;
    }
    defer { DBJ_FREE(ordered); }

    int ok = appendHTMLString(buffer, "<style>\n");
    for (size_t i = count; ok && i > 0; i--)
    {
        const dom_node *tag = ordered[i - 1]->node;
        if (!tag)
            continue;

        /* <style>'s own text child, or the fetched CSS parser.c's collectStylesheet
           attaches as a <link>'s one child -- both are DOM_TEXT, same as any other
           parsed text node, so no HTML_ELEMENT_LINK special case is needed here. */
        for (const dom_node *child = tag->first; child; child = child->next)
        {
            if (child->kind == DOM_TEXT && !appendSlice(buffer, child->text.content))
            {
                ok = 0;
                break;
            }
        }

        if (ok)
            ok = appendHTMLString(buffer, "\n");
    }
    if (ok)
        ok = appendHTMLString(buffer, "</style>\n");

    return ok;
}

static int isStylesheetLink(const dom_node *tag)
{
    if (!tag || tag->kind != DOM_ELEMENT || tag->element.html.enum_ != HTML_ELEMENT_LINK)
        return 0;

    const dom_attr *rel = dom_attr_find(tag->element.attrs, "rel");
    return rel && slice_has_word(rel->value, "stylesheet") &&
           tag->first && tag->first->kind == DOM_TEXT;
}

static int hasChildElement(const dom_node *tag, html_element_enum kind)
{
    for (const dom_node *child = tag ? tag->first : nullptr; child; child = child->next)
    {
        if (child->kind == DOM_ELEMENT && child->element.html.enum_ == kind)
            return 1;
    }
    return 0;
}

static int containsTagElement(const dom_node *nodes, html_element_enum kind)
{
    for (const dom_node *node = nodes; node; node = node->next)
    {
        if (node->kind == DOM_ELEMENT && node->element.html.enum_ == kind)
            return 1;
        if (containsTagElement(node->first, kind))
            return 1;
    }
    return 0;
}

static int appendParsedNode(HtmlBuffer *buffer, const dom_node *node,
                            const StyleNode *styles);

static int appendParsedElement(HtmlBuffer *buffer, const dom_node *node,
                               const StyleNode *styles)
{
    if (node->kind == DOM_TEXT)
        return appendSlice(buffer, node->text.content);

    if (node->element.html.enum_ == HTML_ELEMENT_STYLE || isStylesheetLink(node) ||
        node->element.generated)
        return 1;

    if (!appendTagStart(buffer, node))
        return 0;

    if (node->element.html.enum_ == HTML_ELEMENT_HTML && !hasChildElement(node, HTML_ELEMENT_HEAD) &&
        (!appendHTMLString(buffer, "<head>\n") ||
         !appendParsedStyles(buffer, styles) ||
         !appendHTMLString(buffer, "</head>\n")))
        return 0;

    if (node->element.html.enum_ == HTML_ELEMENT_HEAD &&
        !appendParsedStyles(buffer, styles))
        return 0;

    /* DBJ_IS_VOID_TAG wants a NUL-terminated name; element.name is a slice into
       the source. A name this macro's own list could ever match is well within
       this buffer (html_element.h's own name table tops out at 10 bytes), so
       truncating anything longer still correctly matches nothing. */
    char nameBuf[32] = {0};
    size_t nameLen = slice_len(node->element.name) < sizeof(nameBuf) - 1
                          ? slice_len(node->element.name)
                          : sizeof(nameBuf) - 1;
    memcpy(nameBuf, slice_ptr(node->element.name), nameLen);
    const char *name = nameBuf;    /* decayed to a pointer: DBJ_IS_VOID_TAG's (name_) ? ... then tests a value, not an array address */
    if (DBJ_IS_VOID_TAG(name))
        return 1;

    if (!appendParsedNode(buffer, node->first, styles) ||
        !appendHTMLString(buffer, "</") ||
        !appendSlice(buffer, node->element.name) ||
        !appendHTMLString(buffer, ">"))
        return 0;

    return 1;
}

static int appendParsedNode(HtmlBuffer *buffer, const dom_node *node,
                            const StyleNode *styles)
{
    for (; node; node = node->next)
    {
        if (!appendParsedElement(buffer, node, styles))
            return 0;
    }
    return 1;
}

serialized_html_ptr_result serialize_parsed_html(const Tab *tab)
{
    if (!tab || !tab->DOM)
        return DBJ_RESULT_ERR(SerializedHtmlPtr, SERIALIZE_ERR_NULL_TAB, __func__, "null tab or DOM");

    HtmlBuffer buffer = {0};
    int ok = 1;
    defer { if (!ok) DBJ_FREE(buffer.data); }

    int hasHtml = 0;
    int hasHead = 0;
    int hasBody = 0;

    hasHtml = containsTagElement(tab->DOM, HTML_ELEMENT_HTML);
    for (const dom_node *node = tab->DOM; node; node = node->next)
    {
        if (node->kind == DOM_ELEMENT)
        {
            hasHead |= node->element.html.enum_ == HTML_ELEMENT_HEAD;
            hasBody |= node->element.html.enum_ == HTML_ELEMENT_BODY;
        }
    }

    ok = appendHTMLString(&buffer, "<!doctype html>\n");
    if (ok && !hasHtml)
    {
        ok = appendHTMLString(&buffer, "<html>\n");
        if (ok && !hasHead)
            ok = appendHTMLString(&buffer, "<head>\n") &&
                 appendParsedStyles(&buffer, tab->stylenodes) &&
                 appendHTMLString(&buffer, "</head>\n");

        if (ok && hasHead)
        {
            for (const dom_node *node = tab->DOM; ok && node; node = node->next)
            {
                if (node->kind == DOM_ELEMENT && node->element.html.enum_ == HTML_ELEMENT_HEAD)
                    ok = appendParsedElement(&buffer, node, tab->stylenodes);
            }
        }

        /* dom_parse() never makes a node for "<!doctype ...>" -- unlike old
           buildDOM(), there is no HTML_ELEMENT_DOCTYPE node to skip here. */
        if (ok && hasBody)
        {
            for (const dom_node *node = tab->DOM; ok && node; node = node->next)
            {
                if (node->kind == DOM_ELEMENT && node->element.html.enum_ == HTML_ELEMENT_HEAD)
                    continue;
                ok = appendParsedElement(&buffer, node, tab->stylenodes);
            }
        }
        else if (ok)
        {
            ok = appendHTMLString(&buffer, "<body>\n");

            for (const dom_node *node = tab->DOM; ok && node; node = node->next)
            {
                if (node->kind == DOM_ELEMENT && node->element.html.enum_ == HTML_ELEMENT_HEAD)
                    continue;
                ok = appendParsedElement(&buffer, node, tab->stylenodes);
            }
        }

        if (ok && !hasBody)
            ok = appendHTMLString(&buffer, "</body>\n");
        if (ok)
            ok = appendHTMLString(&buffer, "</html>");
    }
    else if (ok)
    {
        ok = appendParsedNode(&buffer, tab->DOM, tab->stylenodes);
    }

    if (!ok)
        return DBJ_RESULT_FATAL(SerializedHtmlPtr, SERIALIZE_ERR_ALLOC_FAILED, __func__, "failed to allocate serialization buffer");

    return DBJ_RESULT_OK(SerializedHtmlPtr, buffer.data);
}
