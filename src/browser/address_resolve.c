#include "browser/address_resolve.h"
#include "utils/dbj_config.h"
#include <dbj_alloc.h>
#include <dbj_defer.h>
#include <ctype.h>
#include <string.h>
#include <stdio.h>

/* A scheme (file://, https://, ...), or one space-free word with a dot in it (bbc.com),
   is treated as a URL as-is. Everything else is a search query. Cheap and unambiguous,
   not a guess in the middle -- see search_from_address_bar.md's "Decision and reason". */
[[nodiscard]] static bool looks_like_url(const char *text)
{
    if (strstr(text, "://"))
        return true;
    for (const char *at = text; *at; at++)
        if (isspace((unsigned char)*at))
            return false;
    return strchr(text, '.') != nullptr;
}

/* Percent-encodes text for use as one query-string value. '%' + two hex digits per byte
   outside the unreserved set, a literal '+' for space (the common search-engine form). */
[[nodiscard]] static char *percent_encode(const char *text)
{
    size_t len = strlen(text);
    char *out = DBJ_MALLOC(len * 3 + 1);
    if (!out)
        return nullptr;

    size_t pos = 0;
    for (size_t at = 0; at < len; at++)
    {
        unsigned char ch = (unsigned char)text[at];
        if (isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~')
            out[pos++] = (char)ch;
        else if (ch == ' ')
            out[pos++] = '+';
        else
        {
            sprintf(out + pos, "%%%02X", ch);
            pos += 3;
        }
    }
    out[pos] = '\0';
    return out;
}

/* dbj_config.search_url with its one "%s" replaced by encodedQuery. Returns a copy of the
   template as-is if it has no "%s" -- a malformed speculator.ini value should not crash,
   just fail to search usefully, same spirit as the rest of dbj_config's "never a crash". */
[[nodiscard]] static char *build_search_url(const char *encodedQuery)
{
    const char *template_ = dbj_config.search_url;
    const char *placeholder = strstr(template_, "%s");
    if (!placeholder)
        return DBJ_STRDUP(template_);

    size_t prefixLen = (size_t)(placeholder - template_);
    size_t queryLen = strlen(encodedQuery);
    size_t suffixLen = strlen(placeholder + 2);

    char *url = DBJ_MALLOC(prefixLen + queryLen + suffixLen + 1);
    if (!url)
        return nullptr;

    memcpy(url, template_, prefixLen);
    memcpy(url + prefixLen, encodedQuery, queryLen);
    memcpy(url + prefixLen + queryLen, placeholder + 2, suffixLen + 1 /* NUL too */);
    return url;
}

char *resolve_address_bar_input(const char *text)
{
    if (looks_like_url(text))
        return DBJ_STRDUP(text);

    char *encoded = percent_encode(text);
    if (!encoded)
        return nullptr;
    defer { DBJ_FREE(encoded); }

    return build_search_url(encoded);
}
