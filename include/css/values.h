#pragma once

/*
    Reading property values: var() replacement and lengths, calc() included.
    See architecture/feasible/application/css_values/css_values.md.
*/

#include "html/dom_node.h"

/* Room for one property's value, ending NUL included. */
constexpr size_t cssValueSize = 1024;

/* Copies value into out, NUL-terminated, with every var() replaced by its text as
   seen from tag. False if a var() cannot be replaced or the result does not fit. */
[[nodiscard]] bool css_value_expand(const dom_node *tag, dbj_str_slice value, char out[static cssValueSize]);

/* Sets a custom property ("--name") on tag, replacing one it already has.
   False when out of memory. */
[[nodiscard]] bool css_custom_property_set(dom_node *tag, dbj_str_slice name, dbj_str_slice value);
void css_custom_properties_free(css_custom_property *list);

/* Reads the length value starts with. Text that is no length at all reads as auto.
   False for a malformed calc(), and for min(), max() and clamp(). */
[[nodiscard]] bool css_length_read(const char *value, css_length *out);

/* Reads a "content" value made of quoted strings into out, NUL-terminated.
   False if it is anything else, such as none, attr() or an image. */
[[nodiscard]] bool css_content_read(const char *value, char out[static cssValueSize]);

/* The end of the part value starts with: parts of a value such as "0 calc(1px + 2px)"
   end at a space, or right after a ')'. */
[[nodiscard]] const char *css_value_part_end(const char *value);

