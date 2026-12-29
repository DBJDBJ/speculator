#pragma once

#include <stddef.h>

[[nodiscard]] size_t find_suggestions(const char *prefix, const char **matches, size_t capacity);

