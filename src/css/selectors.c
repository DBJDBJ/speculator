#include "css/selectors.h"

#include <dbj_alloc.h>

#include <string.h>
#include <strings.h>

/* Tag and attribute names ignore case in HTML; classes, ids and attribute
   values do not. */
[[nodiscard]] static bool same_name(dbj_str_slice one, dbj_str_slice two)
{
    return slice_len(one) == slice_len(two) &&
           strncasecmp(slice_ptr(one), slice_ptr(two), slice_len(one)) == 0;
}

[[nodiscard]] static bool same_text(dbj_str_slice one, dbj_str_slice two)
{
    return slice_len(one) == slice_len(two) &&
           memcmp(slice_ptr(one), slice_ptr(two), slice_len(one)) == 0;
}

[[nodiscard]] static bool starts_with(dbj_str_slice text, dbj_str_slice prefix)
{
    return slice_len(prefix) <= slice_len(text) &&
           memcmp(slice_ptr(text), slice_ptr(prefix), slice_len(prefix)) == 0;
}

[[nodiscard]] static bool ends_with(dbj_str_slice text, dbj_str_slice suffix)
{
    size_t textLen = slice_len(text), suffixLen = slice_len(suffix);
    return suffixLen <= textLen &&
           memcmp(slice_ptr(text) + (textLen - suffixLen), slice_ptr(suffix), suffixLen) == 0;
}

[[nodiscard]] static bool contains(dbj_str_slice text, dbj_str_slice part)
{
    size_t textLen = slice_len(text), partLen = slice_len(part);
    for (size_t offset = 0; offset + partLen <= textLen; offset++)
        if (memcmp(slice_ptr(text) + offset, slice_ptr(part), partLen) == 0)
            return true;
    return false;
}

/* Case-sensitive, unlike slice_has_word(): attribute values do not ignore case. */
[[nodiscard]] static bool has_attr_word(dbj_str_slice text, dbj_str_slice word)
{
    for (dbj_str_slice next = slice_next_word(&text); slice_len(next); next = slice_next_word(&text))
        if (same_text(next, word))
            return true;
    return false;
}

[[nodiscard]] static bool matches_lang(dbj_str_slice text, dbj_str_slice value)
{
    return same_text(text, value) ||
           (starts_with(text, value) && slice_len(text) > slice_len(value) &&
            slice_ptr(text)[slice_len(value)] == '-');
}

[[nodiscard]] static const dom_attr *find_attribute(const dom_node *node, dbj_str_slice name)
{
    for (const dom_attr *attr = node->element.attrs; attr; attr = attr->next)
        if (same_name(attr->name, name))
            return attr;
    return nullptr;
}

[[nodiscard]] static bool has_class(const dom_node *node, dbj_str_slice name)
{
    const dom_attr *attr = dom_attr_find(node->element.attrs, "class");
    if (!attr)
        return false;
    dbj_str_slice rest = attr->value;
    for (dbj_str_slice word = slice_next_word(&rest); slice_len(word); word = slice_next_word(&rest))
        if (same_text(word, name))
            return true;
    return false;
}

/* text_word between elements does not count for :first-child and :last-child. */
[[nodiscard]] static bool is_first_child(const dom_node *node)
{
    for (const dom_node *other = node->prev; other; other = other->prev)
        if (other->kind == DOM_ELEMENT)
            return false;
    return true;
}

[[nodiscard]] static bool is_last_child(const dom_node *node)
{
    for (const dom_node *other = node->next; other; other = other->next)
        if (other->kind == DOM_ELEMENT)
            return false;
    return true;
}

[[nodiscard]] static bool part_matches(const css_part *part, const dom_node *node)
{
    switch (part->kind)
    {
    case CSS_PART_ANY:
        return true;
    case CSS_PART_TAG:
        return same_name(node->element.name, part->name);
    case CSS_PART_CLASS:
        return has_class(node, part->name);
    case CSS_PART_ID:
    {
        const dom_attr *attr = dom_attr_find(node->element.attrs, "id");
        return attr && same_text(attr->value, part->name);
    }
    case CSS_PART_ATTR_PRESENT:
        return find_attribute(node, part->name) != nullptr;
    case CSS_PART_ATTR_EQUALS:
    {
        const dom_attr *attr = find_attribute(node, part->attr.name);
        if (!attr)
            return false;
        dbj_str_slice value = part->attr.value;
        /* An empty value never matches any operator but EQUALS -- same rule the
           CSS spec gives for ~=, |=, ^=, $=, *=. */
        switch (part->attr.op)
        {
        case CSS_ATTR_EQUALS:    return same_text(attr->value, value);
        case CSS_ATTR_WORD:      return slice_len(value) && has_attr_word(attr->value, value);
        case CSS_ATTR_LANG:      return slice_len(value) && matches_lang(attr->value, value);
        case CSS_ATTR_PREFIX:    return slice_len(value) && starts_with(attr->value, value);
        case CSS_ATTR_SUFFIX:    return slice_len(value) && ends_with(attr->value, value);
        case CSS_ATTR_SUBSTRING: return slice_len(value) && contains(attr->value, value);
        }
        return false;
    }
    case CSS_PART_ROOT:
        return !node->parent;
    case CSS_PART_FIRST_CHILD:
        return is_first_child(node);
    case CSS_PART_LAST_CHILD:
        return is_last_child(node);
    }
    return false;
}

/* Does the selector made of the first count parts match node? Read last part
   first: that one names node itself, the ones before it name its ancestors. */
[[nodiscard]] static bool parts_match(size_t count, const css_part parts[static count], const dom_node *node)
{
    for (size_t i = count - 1; node && part_matches(&parts[i], node); i--)
    {
        if (i == 0)
            return true;
        switch (parts[i].join)
        {
        case CSS_JOIN_SAME:
            break;
        case CSS_JOIN_CHILD:
            node = node->parent;
            break;
        case CSS_JOIN_DESCENDANT:
            /* Any ancestor may be the one, so each is tried with all that is left. */
            for (node = node->parent; node; node = node->parent)
                if (parts_match(i, parts, node))
                    return true;
            return false;
        }
    }
    return false;
}

bool css_rules_match(dom_node *root, const css_rule *rules)
{
    int depth = 0;
    for (dom_node *node = root; node; node = (dom_node *)dom_next(node, root, &depth))
    {
        if (node->kind != DOM_ELEMENT)
            continue;

        css_content_node **lists[] = {
            [CSS_TARGET_ELEMENT] = &node->element.styleContentNodes,
            [CSS_TARGET_BEFORE] = &node->element.beforeContentNodes,
            [CSS_TARGET_AFTER] = &node->element.afterContentNodes,
        };
        for (const css_rule *rule = rules; rule; rule = rule->next)
        {
            if ((rule->media && !rule->media->holds) || !parts_match(rule->part_count, rule->parts, node))
                continue;

            css_content_node *match = DBJ_MALLOC(sizeof(*match));
            if (!match)
                return false;
            match->content = slice_ptr(rule->declarations);
            match->len = (int)slice_len(rule->declarations);
            match->specificity = rule->specificity;

            /* After every match that is weaker or equal: rules come in page
               order, so among equals the later one ends up last, and wins. */
            css_content_node **link = lists[rule->target];
            while (*link && (*link)->specificity <= match->specificity)
                link = &(*link)->next;
            match->next = *link;
            *link = match;
        }
    }
    return true;
}
