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
static size_t cache_limit = 0; /* in bytes */

/* The user's own cache folder, as the XDG Base Directory rules have it. */
[[nodiscard]] static cache_t *open_cache(size_t limit)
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
    return cache_open(folder, (int64_t)limit);
}

void network_init(int cacheMegabytes)
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    if (cacheMegabytes <= 0)
        return;
    cache_limit = (size_t)cacheMegabytes * 1024 * 1024;
    cache = open_cache(cache_limit);
    if (!cache)
        DBJ_WARN_LOG("network_init: the cache cannot be used, everything will be downloaded");
}

empty_cache_outcome network_empty_cache(void)
{
    if (!cache)
        return CACHE_NOT_IN_USE;
    return cache_empty(cache) ? CACHE_EMPTIED : CACHE_NOT_EMPTIED;
}

static void prune_cache(void)
{
    if (!cache)
        return;
    int outcome = cache_prune(cache, cache_limit);
    if (outcome == cache_prune_warning)
        DBJ_WARN_LOG("the cache is nearly full; raise cache_folders_max_size in speculator.ini to keep more");
    else if (outcome != cache_prune_ok)
        DBJ_ERR_LOG("the cache could not be brought back within its limit");
}

void network_shutdown(void)
{
    prune_cache();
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

constexpr size_t header_size = 1024;

/* What the cache wants to know of a response, with the room for its text. */
typedef struct
{
    cache_headers_t headers;
    char cacheControl[header_size], expires[header_size], date[header_size];
    char age[header_size], etag[header_size], lastModified[header_size];
} site_headers_t;

[[nodiscard]] static bool read_headers(CURL *curl, site_headers_t *site)
{
    cache_headers_t *headers = &site->headers;
    return read_header(curl, "Cache-Control", header_size, site->cacheControl, &headers->cache_control) &&
           read_header(curl, "Expires", header_size, site->expires, &headers->expires) &&
           read_header(curl, "Date", header_size, site->date, &headers->date) &&
           read_header(curl, "Age", header_size, site->age, &headers->age) &&
           read_header(curl, "ETag", header_size, site->etag, &headers->etag) &&
           read_header(curl, "Last-Modified", header_size, site->lastModified, &headers->last_modified);
}

/* The bytes of copy as memory of our own; data is nullptr when there is none left. */
[[nodiscard]] static binary_fetch take_copy(const cache_copy_t *copy)
{
    char *data = DBJ_MALLOC(copy->size + 1);
    if (!data)
        return (binary_fetch){.data = nullptr, .size = 0};
    memcpy(data, copy->bytes, copy->size + 1); /* with its '\0' */
    return (binary_fetch){.data = data, .size = copy->size};
}

/* How long to wait for a site, in seconds: to connect, and then for any data at all.
   There is no limit on a whole download, which may be large and slow. */
constexpr long connect_timeout = 10;
constexpr long silence_timeout = 30;

typedef struct
{
    long status; /* 0: the site gave no complete answer */
    binary_fetch body;
    char *redirect; /* the address it sends us on to, or nullptr */
} site_answer_t;

/* Adds "name: value" to list, which stays as it was when there is no value. */
static void add_condition(struct curl_slist **list, const char *name, const char *value)
{
    if (!value)
        return;
    size_t size = strlen(name) + strlen(value) + sizeof ": ";
    char *line = DBJ_MALLOC(size);
    if (!line)
        return;
    defer { DBJ_FREE(line); }
    snprintf(line, size, "%s: %s", name, value);
    struct curl_slist *longer = curl_slist_append(*list, line);
    if (longer)
        *list = longer;
}

/* One question to the site, about url only: a redirect is not followed. With a copy that
   may be old the question is whether it changed; if not, that copy is the answer, as
   status 200. */
[[nodiscard]] static site_answer_t ask_site(const char *url, const cache_found_t *found, const atomic_bool *cancelled)
{
    site_answer_t answer = {0};
    if (!thread_curl)
        thread_curl = curl_easy_init();
    CURL *curl = thread_curl;
    if (!curl)
        return answer;
    curl_easy_reset(curl); /* the options only: connections stay open */

    response_t response = {
        .data = nullptr,
        .size = 0
    };
    defer { DBJ_FREE(response.data); }

    bool haveCopy = found->tag == CACHE_MAY_BE_OLD;
    struct curl_slist *conditions = nullptr;
    defer { curl_slist_free_all(conditions); }
    if (haveCopy)
    {
        add_condition(&conditions, "If-None-Match", found->may_be_old.etag);
        add_condition(&conditions, "If-Modified-Since", found->may_be_old.last_modified);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, conditions);
    }
    defer { curl_easy_setopt(curl, CURLOPT_HTTPHEADER, nullptr); }

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_response);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, ""); /* every compression libcurl can undo */
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, connect_timeout);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L); /* bytes per second */
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, silence_timeout);
    if (cancelled)
    {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, check_cancellation);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancelled);
    }

    if (curl_easy_perform(curl) != CURLE_OK)
        return answer;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &answer.status);

    char *redirect = nullptr;
    curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &redirect);
    if (redirect)
    {
        answer.redirect = DBJ_STRDUP(redirect);
        return answer;
    }

    site_headers_t site = {0};
    bool readable = read_headers(curl, &site);
    if (answer.status == 304 && haveCopy)
    {
        /* without its headers the copy merely stays old, and the site is asked again next time */
        if (readable)
            cache_not_changed(cache, url, &site.headers);
        answer.body = take_copy(&found->may_be_old.copy);
        answer.status = 200;
        DBJ_LOG("not changed, from the cache: %s", url);
        return answer;
    }

    if (answer.status == 200 && readable && cache && response.data &&
        cache_keep(cache, url, &site.headers, response.size, (const unsigned char *)response.data) == CACHE_FAILED)
        DBJ_WARN_LOG("ask_site: no copy could be kept of %s", url); /* merely downloaded again */

    answer.body = (binary_fetch){.data = response.data, .size = response.size};
    response.data = nullptr; /* handed over */
    return answer;
}

/* From the cache when it has a copy that will do, otherwise from the site. Redirects are
   followed here, not by libcurl: every address on the way has its own copy, and a question
   about one copy must not reach another address. */
[[nodiscard]] static binary_fetch fetch_web(const char *url, cache_reason_t reason, const atomic_bool *cancelled, long *statusOut)
{
    constexpr int maxRedirects = 30; /* as libcurl has it */
    *statusOut = 0;
    char *next = nullptr;
    defer { DBJ_FREE(next); }
    for (int i = 0; i <= maxRedirects; i++)
    {
        const char *address = next ? next : url;
        cache_found_t found = cache_find(cache, address, reason);
        defer { cache_found_release(&found); }
        if (found.tag == CACHE_GOOD)
        {
            binary_fetch copy = take_copy(&found.good);
            if (copy.data)
            {
                DBJ_LOG("from the cache: %s", address);
                *statusOut = 200;
                return copy;
            }
        }

        site_answer_t answer = ask_site(address, &found, cancelled);
        if (!answer.redirect)
        {
            *statusOut = answer.status;
            return answer.body;
        }
        DBJ_FREE(next);
        next = answer.redirect;
        /* a site must not send us to a file on this computer */
        if (strncasecmp(next, "http://", 7) != 0 && strncasecmp(next, "https://", 8) != 0)
            break;
    }
    return (binary_fetch){.data = nullptr, .size = 0};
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

    long status = 0;
    result = fetch_web(url, reason, cancelled, &status);
    if (status != 200)
    {
        DBJ_FREE(result.data);
        result = (binary_fetch){.data = nullptr, .size = 0};
    }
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

    long status = 0;
    char *body = fetch_web(url, reason, cancelled, &status).data;
    if (status != 0 && status != 200)
    {
        DBJ_FREE(body);
        char detail[32];
        snprintf(detail, sizeof(detail), "HTTP %ld", status);
        return error_page(url, detail);
    }
    return body ? body : error_page(url, "Could not connect, or the site stopped answering");
}
