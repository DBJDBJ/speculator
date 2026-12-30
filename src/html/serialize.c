#include "html/dom_node.h"
#include "browser/tabs.h"
#include "browser/page.h"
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
} html_buffer;

[[nodiscard]] static bool append_html(html_buffer *buffer, const char *text, size_t length)
{
    if (!text || length == 0)
        return true;

    if (length > (size_t)-1 - buffer->length - 1)
        return false;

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
            return false;
        buffer->data = data;
        buffer->capacity = capacity;
    }

    memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return true;
}

[[nodiscard]] static bool append_html_string(html_buffer *buffer, const char *text)
{
    return text ? append_html(buffer, text, strlen(text)) : true;
}

/* dom_node names, attribute names/values and text content are slices into the
   page source: never NUL-terminated, so append_html_string (which strlen()s)
   isn't safe on them. append_html already takes an explicit length. */
[[nodiscard]] static bool append_slice(html_buffer *buffer, dbj_str_slice slice)
{
    return append_html(buffer, slice_ptr(slice), slice_len(slice));
}

[[nodiscard]] static bool append_tag_start(html_buffer *buffer, const dom_node *tag)
{
    if (!append_html_string(buffer, "<") ||
        !append_slice(buffer, tag->element.name))
        return false;

    for (const dom_attr *attr = tag->element.attrs; attr; attr = attr->next)
    {
        if (!append_html_string(buffer, " ") ||
            !append_slice(buffer, attr->name) ||
            !append_html_string(buffer, "=\"") ||
            !append_slice(buffer, attr->value) ||
            !append_html_string(buffer, "\""))
            return false;
    }

    return append_html_string(buffer, ">");
}

[[nodiscard]] static bool append_parsed_styles(html_buffer *buffer, const css_style_node *styles)
{
    size_t count = 0;
    for (const css_style_node *node = styles; node; node = node->next)
        count++;

    const css_style_node **ordered = nullptr;
    if (count)
    {
        ordered = DBJ_MALLOC(count * sizeof(*ordered));
        if (!ordered)
            return false;

        size_t i = 0;
        for (const css_style_node *node = styles; node; node = node->next)
            ordered[i++] = node;
    }
    defer { DBJ_FREE(ordered); }

    bool ok = append_html_string(buffer, "<style>\n");
    for (size_t i = count; ok && i > 0; i--)
    {
        const dom_node *tag = ordered[i - 1]->node;
        if (!tag)
            continue;

        /* <style>'s own text child, or the fetched CSS parser.c's collect_stylesheet
           attaches as a <link>'s one child -- both are DOM_TEXT, same as any other
           parsed text node, so no HTML_ELEMENT_LINK special case is needed here. */
        for (const dom_node *child = tag->first; child; child = child->next)
        {
            if (child->kind == DOM_TEXT && !append_slice(buffer, child->text.content))
            {
                ok = false;
                break;
            }
        }

        if (ok)
            ok = append_html_string(buffer, "\n");
    }
    if (ok)
        ok = append_html_string(buffer, "</style>\n");

    return ok;
}

[[nodiscard]] static bool is_stylesheet_link(const dom_node *tag)
{
    if (!tag || tag->kind != DOM_ELEMENT || tag->element.html.enum_ != HTML_ELEMENT_LINK)
        return false;

    const dom_attr *rel = dom_attr_find(tag->element.attrs, "rel");
    return rel && slice_has_word(rel->value, "stylesheet") &&
           tag->first && tag->first->kind == DOM_TEXT;
}

[[nodiscard]] static bool has_child_element(const dom_node *tag, html_element_enum kind)
{
    for (const dom_node *child = tag ? tag->first : nullptr; child; child = child->next)
    {
        if (child->kind == DOM_ELEMENT && child->element.html.enum_ == kind)
            return true;
    }
    return false;
}

[[nodiscard]] static bool contains_tag_element(const dom_node *nodes, html_element_enum kind)
{
    for (const dom_node *node = nodes; node; node = node->next)
    {
        if (node->kind == DOM_ELEMENT && node->element.html.enum_ == kind)
            return true;
        if (contains_tag_element(node->first, kind))
            return true;
    }
    return false;
}

[[nodiscard]] static bool append_parsed_node(html_buffer *buffer, const dom_node *node,
                            const css_style_node *styles);

[[nodiscard]] static bool append_parsed_element(html_buffer *buffer, const dom_node *node,
                               const css_style_node *styles)
{
    if (node->kind == DOM_TEXT)
        return append_slice(buffer, node->text.content);

    if (node->element.html.enum_ == HTML_ELEMENT_STYLE || is_stylesheet_link(node) ||
        node->element.generated)
        return true;

    if (!append_tag_start(buffer, node))
        return false;

    if (node->element.html.enum_ == HTML_ELEMENT_HTML && !has_child_element(node, HTML_ELEMENT_HEAD) &&
        (!append_html_string(buffer, "<head>\n") ||
         !append_parsed_styles(buffer, styles) ||
         !append_html_string(buffer, "</head>\n")))
        return false;

    if (node->element.html.enum_ == HTML_ELEMENT_HEAD &&
        !append_parsed_styles(buffer, styles))
        return false;

    if (html_element_is_void(node->element.html.enum_))
        return true;

    if (!append_parsed_node(buffer, node->first, styles) ||
        !append_html_string(buffer, "</") ||
        !append_slice(buffer, node->element.name) ||
        !append_html_string(buffer, ">"))
        return false;

    return true;
}

[[nodiscard]] static bool append_parsed_node(html_buffer *buffer, const dom_node *node,
                            const css_style_node *styles)
{
    for (; node; node = node->next)
    {
        if (!append_parsed_element(buffer, node, styles))
            return false;
    }
    return true;
}

serialized_html_ptr_result serialize_parsed_html(const page_t *page)
{
    if (!page || !page->DOM)
        return DBJ_RESULT_ERR(SerializedHtmlPtr, SERIALIZE_ERR_NULL_TAB, __func__, "null page or DOM");

    html_buffer buffer = {0};
    bool ok = true;
    defer { if (!ok) DBJ_FREE(buffer.data); }

    bool hasHtml = false;
    bool hasHead = false;
    bool hasBody = false;

    hasHtml = contains_tag_element(page->DOM, HTML_ELEMENT_HTML);
    for (const dom_node *node = page->DOM; node; node = node->next)
    {
        if (node->kind == DOM_ELEMENT)
        {
            hasHead |= node->element.html.enum_ == HTML_ELEMENT_HEAD;
            hasBody |= node->element.html.enum_ == HTML_ELEMENT_BODY;
        }
    }

    ok = append_html_string(&buffer, "<!doctype html>\n");
    if (ok && !hasHtml)
    {
        ok = append_html_string(&buffer, "<html>\n");
        if (ok && !hasHead)
            ok = append_html_string(&buffer, "<head>\n") &&
                 append_parsed_styles(&buffer, page->stylenodes) &&
                 append_html_string(&buffer, "</head>\n");

        if (ok && hasHead)
        {
            for (const dom_node *node = page->DOM; ok && node; node = node->next)
            {
                if (node->kind == DOM_ELEMENT && node->element.html.enum_ == HTML_ELEMENT_HEAD)
                    ok = append_parsed_element(&buffer, node, page->stylenodes);
            }
        }

        /* dom_parse() never makes a node for "<!doctype ...>" -- unlike old
           buildDOM(), there is no HTML_ELEMENT_DOCTYPE node to skip here. */
        if (ok && hasBody)
        {
            for (const dom_node *node = page->DOM; ok && node; node = node->next)
            {
                if (node->kind == DOM_ELEMENT && node->element.html.enum_ == HTML_ELEMENT_HEAD)
                    continue;
                ok = append_parsed_element(&buffer, node, page->stylenodes);
            }
        }
        else if (ok)
        {
            ok = append_html_string(&buffer, "<body>\n");

            for (const dom_node *node = page->DOM; ok && node; node = node->next)
            {
                if (node->kind == DOM_ELEMENT && node->element.html.enum_ == HTML_ELEMENT_HEAD)
                    continue;
                ok = append_parsed_element(&buffer, node, page->stylenodes);
            }
        }

        if (ok && !hasBody)
            ok = append_html_string(&buffer, "</body>\n");
        if (ok)
            ok = append_html_string(&buffer, "</html>");
    }
    else if (ok)
    {
        ok = append_parsed_node(&buffer, page->DOM, page->stylenodes);
    }

    if (!ok)
        return DBJ_RESULT_FATAL(SerializedHtmlPtr, SERIALIZE_ERR_ALLOC_FAILED, __func__, "failed to allocate serialization buffer");

    return DBJ_RESULT_OK(SerializedHtmlPtr, buffer.data);
}
