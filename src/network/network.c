#include "network/network.h"
#include <curl/curl.h>

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void networkInit(void)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

void networkShutdown(void)
{
    curl_global_cleanup();
}

typedef struct
{
    char *data;
    size_t size;
    size_t capacity;
} Response;

static size_t writeResponse(void *contents, size_t size, size_t nmemb, void *userp)
{
    Response *response = userp;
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

static int checkCancellation(void *context, curl_off_t downloadTotal, curl_off_t downloaded,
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
static thread_local CURL *threadCurl = nullptr;

void networkThreadEnd(void)
{
    curl_easy_cleanup(threadCurl);
    threadCurl = nullptr;
}

static char *fetchSite(const char *url, const atomic_bool *cancelled, long *statusOut, size_t *sizeOut)
{
    if (!threadCurl)
        threadCurl = curl_easy_init();
    CURL *curl = threadCurl;
    if (!curl)
        return nullptr;
    curl_easy_reset(curl); /* the options only: connections stay open */

    Response response = {
        .data = nullptr,
        .size = 0
    };
    int ok = 0;
    defer { if (!ok) DBJ_FREE(response.data); }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeResponse);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    if (cancelled)
    {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, checkCancellation);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancelled);
    }

    /* Follow redirects */
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

    CURLcode result = curl_easy_perform(curl);

    if (result == CURLE_OK)
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, statusOut);

    if (result != CURLE_OK)
        return nullptr;

    ok = 1;
    *sizeOut = response.size;
    return response.data;
}

/* Builds a minimal HTML page reporting a load failure, so it renders through
 * the normal page pipeline. Strips '<'/'>' from the interpolated text since
 * the tokenizer has no entity-decoding support, so escaping to &lt;/&gt;
 * would just show up literally instead of being neutralized. Not static:
 * src/HTML/parser.c reuses it for a dom_parse() failure, the same "render the
 * failure through the normal pipeline instead of a special UI path" idea. */
char *errorPage(const char *url, const char *detail)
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

ResolvedUrlPtrResult resolveURL(const char *base, const char *href)
{
    if (strstr(href, "://"))
    {
        char *copy = DBJ_STRDUP(href);
        if (!copy)
            return DBJ_RESULT_FATAL(ResolvedUrlPtr, RESOLVE_ERR_ALLOC_FAILED, __func__, "failed to allocate resolved URL");
        return DBJ_RESULT_OK(ResolvedUrlPtr, copy);
    }

    /* Speculator's own file:// convention (file://pages/box_model.html) is
       not a valid RFC 8089 file URL -- fetchUrlSync() above loads it by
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

static char *readLocalFile(const char *path)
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

static char *readLocalFileSized(const char *path, size_t *sizeOut)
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

BinaryFetch fetchUrlSyncBinary(const char *url, const atomic_bool *cancelled)
{
    BinaryFetch result = {.data = nullptr, .size = 0};
    if (!url || (cancelled && atomic_load(cancelled)))
        return result;

    if (!strncasecmp(url, "file://", 7))
    {
        result.data = readLocalFileSized(url + 7, &result.size);
        return result;
    }

    long status = 0;
    char *body = fetchSite(url, cancelled, &status, &result.size);
    if (!body || status != 200)
    {
        DBJ_FREE(body);
        result.size = 0;
        return result;
    }

    result.data = body;
    return result;
}

char *fetchUrlSync(const char *url, const atomic_bool *cancelled)
{
    if (!url || (cancelled && atomic_load(cancelled)))
        return nullptr;

    if (!strncasecmp(url, "file://", 7))
    {
        char *content = readLocalFile(url + 7);
        if (!content)
            return errorPage(url, "File not found");
        return content;
    }

    long status = 0;
    size_t size = 0;
    char *body = fetchSite(url, cancelled, &status, &size);
    if (!body)
        return errorPage(url, "Could not connect");
    int ok = status == 200;
    defer { if (!ok) DBJ_FREE(body); }

    if (!ok)
    {
        char detail[32];
        snprintf(detail, sizeof(detail), "HTTP %ld", status);
        return errorPage(url, detail);
    }

    return body;
}
