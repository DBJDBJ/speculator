#include "network/network.h"
#include "utils/dbj_browser_log.h"

#include <curl/curl.h>

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The one cache, shared by all tabs. nullptr: there is none, everything is downloaded. */
static cache_t *cache = nullptr;

/* The user's own cache folder, as the XDG Base Directory rules have it. */
[[nodiscard]] static cache_t *open_cache(int megabytes)
{
    const char *base = getenv("XDG_CACHE_HOME");
    const char *below = "";
    if (!base || base[0] != '/')
    {
        base = getenv("HOME");
        below = "/.cache";
    }
    if (!base || base[0] != '/')
        return nullptr;

    char folder[4096];
    int length = snprintf(folder, sizeof folder, "%s%s/speculator", base, below);
    if (length < 0 || (size_t)length >= sizeof folder)
        return nullptr;
    return cache_open(folder, (int64_t)megabytes * 1024 * 1024);
}

void network_init(int cacheMegabytes)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    if (cacheMegabytes <= 0)
        return;
    cache = open_cache(cacheMegabytes);
    if (!cache)
        DBJ_WARN_LOG("network_init: the cache cannot be used, everything will be downloaded");
}

void network_shutdown(void)
{
    cache_close(cache);
    cache = nullptr;
    curl_global_cleanup();
}

typedef struct
{
    char *data;
    size_t size;
    size_t capacity;
} response_t;

static size_t write_response(void *contents, size_t size, size_t nmemb, void *userp)
{
    response_t *response = userp;
    if (size && nmemb > SIZE_MAX / size)
        return 0;
    size_t total = size * nmemb;
    if (total > SIZE_MAX - response->size - 1)
        return 0;

    size_t needed = response->size + total + 1;
    if (needed > response->capacity)
    {
        size_t capacity = response->capacity <= SIZE_MAX / 2 ? response->capacity * 2 : needed;
        if (capacity < needed)
            capacity = needed;

        char *data = DBJ_REALLOC(response->data, capacity);
        if (!data)
            return 0;
        response->data = data;
        response->capacity = capacity;
    }

    memcpy(response->data + response->size, contents, total);

    response->size += total;
    response->data[response->size] = '\0';

    return total;
}

static int check_cancellation(void *context, curl_off_t downloadTotal, curl_off_t downloaded,
                             curl_off_t uploadTotal, curl_off_t uploaded)
{
    (void)downloadTotal;
    (void)downloaded;
    (void)uploadTotal;
    (void)uploaded;
    const atomic_bool *cancelled = context;
    return atomic_load(cancelled);
}

/* Kept from one fetch to the next, for its open connections: a page with many pictures would
   otherwise connect again for each. One per thread, since libcurl allows no sharing. */
static thread_local CURL *thread_curl = nullptr;

void network_thread_end(void)
{
    curl_easy_cleanup(thread_curl);
    thread_curl = nullptr;
}

/* Every value the site sent for name, joined by commas, in text; *value is nullptr when
   it sent none. false when they do not fit. */
[[nodiscard]] static bool read_header(CURL *curl, const char *name, size_t size, char text[static size], const char **value)
{
    *value = nullptr;
    size_t used = 0;
    struct curl_header *header = nullptr;
    for (size_t i = 0; curl_easy_header(curl, name, i, CURLH_HEADER, -1, &header) == CURLHE_OK; i++)
    {
        int length = snprintf(text + used, size - used, "%s%s", i ? ", " : "", header->value);
        if (length < 0 || (size_t)length >= size - used)
            return false;
        used += (size_t)length;
        *value = text;
    }
    return true;
}

/* Keeps a complete, successful response. When that fails it is merely downloaded again. */
static void keep_response(CURL *curl, const char *url, const response_t *response)
{
    if (!cache || !response->data)
        return;

    /* After a redirect this is the content of the last address, not of url, which may
       lead elsewhere next time. */
    long redirects = 0;
    curl_easy_getinfo(curl, CURLINFO_REDIRECT_COUNT, &redirects);
    char *lastUrl = nullptr;
    if (redirects > 0)
        curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &lastUrl);
    const char *address = lastUrl ? lastUrl : url;

    constexpr size_t headerSize = 1024;
    char cacheControl[headerSize], expires[headerSize], date[headerSize];
    char age[headerSize], etag[headerSize], lastModified[headerSize];
    cache_headers_t headers = {0};
    if (!read_header(curl, "Cache-Control", headerSize, cacheControl, &headers.cache_control) ||
        !read_header(curl, "Expires", headerSize, expires, &headers.expires) ||
        !read_header(curl, "Date", headerSize, date, &headers.date) ||
        !read_header(curl, "Age", headerSize, age, &headers.age) ||
        !read_header(curl, "ETag", headerSize, etag, &headers.etag) ||
        !read_header(curl, "Last-Modified", headerSize, lastModified, &headers.last_modified))
        return;

    if (cache_keep(cache, address, &headers, response->size, (const unsigned char *)response->data) == CACHE_FAILED)
        DBJ_WARN_LOG("keep_response: no copy could be kept of %s", address);
}

/* The copy to use without asking the site, as memory of our own; data is nullptr when
   there is none. One that may be old is downloaded again: step 3 of cache_storage.md's
   roadmap will ask the site about it instead. */
[[nodiscard]] static binary_fetch find_copy(const char *url, cache_reason_t reason)
{
    binary_fetch result = {.data = nullptr, .size = 0};
    if (!cache)
        return result;

    cache_found_t found = cache_find(cache, url, reason);
    defer { cache_found_release(&found); }
    switch (found.tag)
    {
    case CACHE_NO_COPY:
    case CACHE_MAY_BE_OLD:
        break;
    case CACHE_GOOD:
        result.data = DBJ_MALLOC(found.good.size + 1);
        if (result.data)
        {
            memcpy(result.data, found.good.bytes, found.good.size + 1); /* with its '\0' */
            result.size = found.good.size;
            DBJ_LOG("from the cache: %s", url);
        }
        break;
    }
    return result;
}

[[nodiscard]] static char *fetch_site(const char *url, const atomic_bool *cancelled, long *statusOut, size_t *sizeOut)
{
    if (!thread_curl)
        thread_curl = curl_easy_init();
    CURL *curl = thread_curl;
    if (!curl)
        return nullptr;
    curl_easy_reset(curl); /* the options only: connections stay open */

    response_t response = {
        .data = nullptr,
        .size = 0
    };
    bool ok = false;
    defer { if (!ok) DBJ_FREE(response.data); }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_response);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    if (cancelled)
    {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, check_cancellation);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancelled);
    }

    /* Follow redirects */
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

    CURLcode result = curl_easy_perform(curl);

    if (result == CURLE_OK)
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, statusOut);

    if (result != CURLE_OK)
        return nullptr;

    if (*statusOut == 200)
        keep_response(curl, url, &response);

    ok = true;
    *sizeOut = response.size;
    return response.data;
}

/* Builds a minimal HTML page reporting a load failure, so it renders through
 * the normal page pipeline. Strips '<'/'>' from the interpolated text since
 * the tokenizer has no entity-decoding support, so escaping to &lt;/&gt;
 * would just show up literally instead of being neutralized. Not static:
 * src/html/parser.c reuses it for a dom_parse() failure, the same "render the
 * failure through the normal pipeline instead of a special UI path" idea. */
char *error_page(const char *url, const char *detail)
{
    size_t len = strlen(url) + 1;
    char *safeUrl = DBJ_MALLOC(len);
    if (!safeUrl)
        return nullptr;
    defer { DBJ_FREE(safeUrl); }
    size_t j = 0;
    for (size_t i = 0; url[i]; i++)
        if (url[i] != '<' && url[i] != '>')
            safeUrl[j++] = url[i];
    safeUrl[j] = '\0';

    const char *fmt = "<html><body>Failed to load %s<br>%s</body></html>";
    size_t needed = strlen(fmt) + strlen(safeUrl) + strlen(detail) + 1;
    char *html = DBJ_MALLOC(needed);
    if (html)
        snprintf(html, needed, fmt, safeUrl, detail);
    return html;
}

ResolvedUrlPtrResult resolve_url(const char *base, const char *href)
{
    if (strstr(href, "://"))
    {
        char *copy = DBJ_STRDUP(href);
        if (!copy)
            return DBJ_RESULT_FATAL(ResolvedUrlPtr, RESOLVE_ERR_ALLOC_FAILED, __func__, "failed to allocate resolved URL");
        return DBJ_RESULT_OK(ResolvedUrlPtr, copy);
    }

    /* Speculator's own file:// convention (file://pages/box_model.html) is
       not a valid RFC 8089 file URL -- fetch_url_sync() above loads it by
       stripping the "file://" prefix and opening the rest as a plain
       relative path, so libcurl's strict URL parser rejects it as a base
       (CURLUE_BAD_FILE_URL) before it ever gets to resolve href against
       it. Resolve file:// bases the same simple way they're loaded,
       instead of through the URL API below. */
    if (!strncasecmp(base, "file://", 7))
    {
        const char *basePath = base + 7;
        const char *lastSlash = strrchr(basePath, '/');
        size_t dirLen = lastSlash ? (size_t)(lastSlash - basePath + 1) : 0;

        char *resolved = DBJ_MALLOC(7 + dirLen + strlen(href) + 1);
        if (!resolved)
            return DBJ_RESULT_FATAL(ResolvedUrlPtr, RESOLVE_ERR_ALLOC_FAILED, __func__, "failed to allocate resolved file:// URL");
        memcpy(resolved, "file://", 7);
        memcpy(resolved + 7, basePath, dirLen);
        strcpy(resolved + 7 + dirLen, href);
        return DBJ_RESULT_OK(ResolvedUrlPtr, resolved);
    }

    CURLU *u = curl_url();
    defer { curl_url_cleanup(u); }
    char *out = nullptr;
    defer { curl_free(out); }
    char *result = nullptr;

    if (u &&
        curl_url_set(u, CURLUPART_URL, base, CURLU_GUESS_SCHEME) == CURLUE_OK &&
        curl_url_set(u, CURLUPART_URL, href, 0) == CURLUE_OK &&
        curl_url_get(u, CURLUPART_URL, &out, 0) == CURLUE_OK)
        result = DBJ_STRDUP(out);

    if (!result)
        return DBJ_RESULT_ERR(ResolvedUrlPtr, RESOLVE_ERR_CURL_FAILED, __func__, "failed to resolve URL");
    return DBJ_RESULT_OK(ResolvedUrlPtr, result);
}

[[nodiscard]] static char *read_local_file(const char *path)
{
    FILE *file = fopen(path, "r");
    if (!file)
        return nullptr;
    defer { fclose(file); }

    long length = -1;
    if (fseek(file, 0, SEEK_END) == 0)
        length = ftell(file);

    char *content = nullptr;
    if (length >= 0 && fseek(file, 0, SEEK_SET) == 0)
    {
        content = DBJ_MALLOC((size_t)length + 1);
        if (content)
        {
            size_t count = fread(content, 1, (size_t)length, file);
            content[count] = '\0';
        }
    }
    return content;
}

[[nodiscard]] static char *read_local_file_sized(const char *path, size_t *sizeOut)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return nullptr;
    defer { fclose(file); }

    long length = -1;
    if (fseek(file, 0, SEEK_END) == 0)
        length = ftell(file);

    char *content = nullptr;
    if (length >= 0 && fseek(file, 0, SEEK_SET) == 0)
    {
        content = DBJ_MALLOC((size_t)length);
        if (content)
            *sizeOut = fread(content, 1, (size_t)length, file);
    }
    return content;
}

binary_fetch fetch_url_sync_binary(const char *url, cache_reason_t reason, const atomic_bool *cancelled)
{
    binary_fetch result = {.data = nullptr, .size = 0};
    if (!url || (cancelled && atomic_load(cancelled)))
        return result;

    if (!strncasecmp(url, "file://", 7))
    {
        result.data = read_local_file_sized(url + 7, &result.size);
        return result;
    }

    result = find_copy(url, reason);
    if (result.data)
        return result;

    long status = 0;
    char *body = fetch_site(url, cancelled, &status, &result.size);
    if (!body || status != 200)
    {
        DBJ_FREE(body);
        result.size = 0;
        return result;
    }

    result.data = body;
    return result;
}

char *fetch_url_sync(const char *url, cache_reason_t reason, const atomic_bool *cancelled)
{
    if (!url || (cancelled && atomic_load(cancelled)))
        return nullptr;

    if (!strncasecmp(url, "file://", 7))
    {
        char *content = read_local_file(url + 7);
        if (!content)
            return error_page(url, "File not found");
        return content;
    }

    binary_fetch copy = find_copy(url, reason);
    if (copy.data)
        return copy.data;

    long status = 0;
    size_t size = 0;
    char *body = fetch_site(url, cancelled, &status, &size);
    if (!body)
        return error_page(url, "Could not connect");
    bool ok = status == 200;
    defer { if (!ok) DBJ_FREE(body); }

    if (!ok)
    {
        char detail[32];
        snprintf(detail, sizeof(detail), "HTTP %ld", status);
        return error_page(url, detail);
    }

    return body;
}
