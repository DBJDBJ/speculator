#include "CSS/selectors.h"

#include <dbj_alloc.h>

#include <string.h>
#include <strings.h>

/* Tag and attribute names ignore case in HTML; classes, ids and attribute
   values do not. */
static bool sameName(dbj_str_slice one, dbj_str_slice two)
{
    return slice_len(one) == slice_len(two) &&
           strncasecmp(slice_ptr(one), slice_ptr(two), slice_len(one)) == 0;
}

static bool sameText(dbj_str_slice one, dbj_str_slice two)
{
    return slice_len(one) == slice_len(two) &&
           memcmp(slice_ptr(one), slice_ptr(two), slice_len(one)) == 0;
}

static const dom_attr *findAttribute(const dom_node *node, dbj_str_slice name)
{
    for (const dom_attr *attr = node->element.attrs; attr; attr = attr->next)
        if (sameName(attr->name, name))
            return attr;
    return nullptr;
}

static bool hasClass(const dom_node *node, dbj_str_slice name)
{
    const dom_attr *attr = dom_attr_find(node->element.attrs, "class");
    if (!attr)
        return false;
    dbj_str_slice rest = attr->value;
    for (dbj_str_slice word = slice_next_word(&rest); slice_len(word); word = slice_next_word(&rest))
        if (sameText(word, name))
            return true;
    return false;
}

/* text_word between elements does not count for :first-child and :last-child. */
static bool isFirstChild(const dom_node *node)
{
    for (const dom_node *other = node->prev; other; other = other->prev)
        if (other->kind == DOM_ELEMENT)
            return false;
    return true;
}

static bool isLastChild(const dom_node *node)
{
    for (const dom_node *other = node->next; other; other = other->next)
        if (other->kind == DOM_ELEMENT)
            return false;
    return true;
}

static bool partMatches(const css_part *part, const dom_node *node)
{
    switch (part->kind)
    {
    case CSS_PART_ANY:
        return true;
    case CSS_PART_TAG:
        return sameName(node->element.name, part->name);
    case CSS_PART_CLASS:
        return hasClass(node, part->name);
    case CSS_PART_ID:
    {
        const dom_attr *attr = dom_attr_find(node->element.attrs, "id");
        return attr && sameText(attr->value, part->name);
    }
    case CSS_PART_ATTR_PRESENT:
        return findAttribute(node, part->name) != nullptr;
    case CSS_PART_ATTR_EQUALS:
    {
        const dom_attr *attr = findAttribute(node, part->attr.name);
        return attr && sameText(attr->value, part->attr.value);
    }
    case CSS_PART_ROOT:
        return !node->parent;
    case CSS_PART_FIRST_CHILD:
        return isFirstChild(node);
    case CSS_PART_LAST_CHILD:
        return isLastChild(node);
    }
    return false;
}

/* Does the selector made of the first count parts match node? Read last part
   first: that one names node itself, the ones before it name its ancestors. */
static bool partsMatch(size_t count, const css_part parts[static count], const dom_node *node)
{
    for (size_t i = count - 1; node && partMatches(&parts[i], node); i--)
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
                if (partsMatch(i, parts, node))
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
            if ((rule->media && !rule->media->holds) || !partsMatch(rule->part_count, rule->parts, node))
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
