#include "network/network.h"
#include <dbj_log.h>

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

/* One file on its way: from the cache when that has a copy that will do, otherwise from the
   site. Redirects are followed here, not by libcurl: every address on the way has its own
   copy, and a question about one copy must not reach another address.
   Must stay in place while curl works on it, which has pointers into it. */
typedef struct
{
    CURL *curl;
    const char *url; /* the address asked for; nullptr while this one is not in use */
    char *next;      /* the address a redirect led to, or nullptr */
    int redirects;
    int index;       /* for fetch_urls(): which of its files */
    cache_found_t found;
    response_t response;
    struct curl_slist *conditions;
} transfer_t;

[[nodiscard]] static const char *address_of(const transfer_t *transfer)
{
    return transfer->next ? transfer->next : transfer->url;
}

/* Lets go of all but curl, which can be used again. */
static void release_transfer(transfer_t *transfer)
{
    curl_easy_reset(transfer->curl); /* the options only: connections stay open */
    curl_slist_free_all(transfer->conditions);
    DBJ_FREE(transfer->response.data);
    cache_found_release(&transfer->found);
    DBJ_FREE(transfer->next);
    *transfer = (transfer_t){.curl = transfer->curl};
}

/* true: the cache had it, and it is in *copy. Otherwise curl is ready to ask the site, about
   this address only. With a copy that may be old the question is whether it changed. */
[[nodiscard]] static bool begin_address(transfer_t *transfer, cache_reason_t reason, const atomic_bool *cancelled, binary_fetch *copy)
{
    const char *address = address_of(transfer);
    transfer->found = cache_find(cache, address, reason);
    if (transfer->found.tag == CACHE_GOOD)
    {
        *copy = take_copy(&transfer->found.good);
        if (copy->data)
        {
            DBJ_LOG("from the cache: %s", address);
            return true;
        }
    }

    CURL *curl = transfer->curl;
    curl_easy_reset(curl);
    if (transfer->found.tag == CACHE_MAY_BE_OLD)
    {
        add_condition(&transfer->conditions, "If-None-Match", transfer->found.may_be_old.etag);
        add_condition(&transfer->conditions, "If-Modified-Since", transfer->found.may_be_old.last_modified);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, transfer->conditions);
    }
    curl_easy_setopt(curl, CURLOPT_PRIVATE, transfer);
    curl_easy_setopt(curl, CURLOPT_URL, address);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_response);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer->response);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, ""); /* every compression libcurl can undo */
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, connect_timeout);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L); /* bytes per second */
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, silence_timeout);
    curl_easy_setopt(curl, CURLOPT_PIPEWAIT, 1L); /* rather share a connection than open one more */
    if (cancelled)
    {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, check_cancellation);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancelled);
    }
    return false;
}

/* What came of it, once curl is done with this address. A copy that has not changed is the
   answer, as status 200. */
[[nodiscard]] static site_answer_t end_address(transfer_t *transfer, CURLcode outcome)
{
    site_answer_t answer = {0};
    if (outcome != CURLE_OK)
        return answer;
    CURL *curl = transfer->curl;
    response_t *response = &transfer->response;
    const char *address = address_of(transfer);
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
    if (answer.status == 304 && transfer->found.tag == CACHE_MAY_BE_OLD)
    {
        /* without its headers the copy merely stays old, and the site is asked again next time */
        if (readable)
            cache_not_changed(cache, address, &site.headers);
        answer.body = take_copy(&transfer->found.may_be_old.copy);
        answer.status = 200;
        DBJ_LOG("not changed, from the cache: %s", address);
        return answer;
    }

    if (answer.status == 200 && readable && cache && response->data &&
        cache_keep(cache, address, &site.headers, response->size, (const unsigned char *)response->data) == CACHE_FAILED)
        DBJ_WARN_LOG("end_address: no copy could be kept of %s", address); /* merely downloaded again */

    answer.body = (binary_fetch){.data = response->data, .size = response->size};
    *response = (response_t){0}; /* handed over */
    return answer;
}

/* Turns transfer to the address in redirect, which it takes over. false: that is not
   followed, and transfer is released. */
[[nodiscard]] static bool follow_redirect(transfer_t *transfer, char *redirect)
{
    constexpr int maxRedirects = 30; /* as libcurl has it */
    const char *url = transfer->url;
    int redirects = transfer->redirects + 1;
    int index = transfer->index;
    release_transfer(transfer);
    /* a site must not send us to a file on this computer */
    if (redirects > maxRedirects ||
        (strncasecmp(redirect, "http://", 7) != 0 && strncasecmp(redirect, "https://", 8) != 0))
    {
        DBJ_FREE(redirect);
        return false;
    }
    transfer->url = url;
    transfer->next = redirect;
    transfer->redirects = redirects;
    transfer->index = index;
    return true;
}

/* One file, waited for. *statusOut is 0 when there was no complete answer. */
[[nodiscard]] static binary_fetch fetch_web(const char *url, cache_reason_t reason, const atomic_bool *cancelled, long *statusOut)
{
    binary_fetch body = {.data = nullptr, .size = 0};
    *statusOut = 0;
    if (!thread_curl)
        thread_curl = curl_easy_init();
    if (!thread_curl)
        return body;

    transfer_t transfer = {.curl = thread_curl, .url = url};
    defer { release_transfer(&transfer); }
    while (true)
    {
        if (begin_address(&transfer, reason, cancelled, &body))
        {
            *statusOut = 200;
            return body;
        }
        site_answer_t answer = end_address(&transfer, curl_easy_perform(transfer.curl));
        if (!answer.redirect)
        {
            *statusOut = answer.status;
            return answer.body;
        }
        if (!follow_redirect(&transfer, answer.redirect))
            return body;
    }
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

/* How many files of one page are on their way at the same time. */
constexpr int transfers_at_once = 8;

/* The first file not begun yet, or -1. One whose address is on its way already is passed
   over: once that has arrived, the cache may have it. */
[[nodiscard]] static int next_to_begin(int count, const char *const urls[static count], const bool begun[static count],
                                       const transfer_t transfers[static transfers_at_once])
{
    for (int i = 0; i < count; i++)
    {
        bool wait = begun[i];
        for (int j = 0; j < transfers_at_once && !wait && urls[i]; j++)
            wait = transfers[j].url && strcmp(transfers[j].url, urls[i]) == 0;
        if (!wait)
            return i;
    }
    return -1;
}

void fetch_urls(int count, const char *const urls[static count], cache_reason_t reason, const atomic_bool *cancelled,
                fetch_arrived *arrived, void *context, atomic_int *retries)
{
    constexpr binary_fetch nothing = {.data = nullptr, .size = 0};
    transfer_t transfers[transfers_at_once] = {0};
    bool *begun = DBJ_CALLOC((size_t)count, sizeof *begun);
    defer { DBJ_FREE(begun); }
    bool *retriedOnce = DBJ_CALLOC((size_t)count, sizeof *retriedOnce);
    defer { DBJ_FREE(retriedOnce); }
    CURLM *multi = curl_multi_init();
    bool usable = begun && retriedOnce && multi;
    for (int i = 0; i < transfers_at_once && usable; i++)
        usable = (transfers[i].curl = curl_easy_init()) != nullptr;

    int busy = 0;
    while (usable && !atomic_load(cancelled))
    {
        /* begin as many as there is room for */
        for (int i = 0; i < transfers_at_once; i++)
        {
            transfer_t *transfer = &transfers[i];
            while (!transfer->url && !atomic_load(cancelled))
            {
                int index = next_to_begin(count, urls, begun, transfers);
                if (index < 0)
                    break;
                begun[index] = true;
                if (!urls[index] || !strncasecmp(urls[index], "file://", 7))
                {
                    arrived(context, index, fetch_url_sync_binary(urls[index], reason, cancelled));
                    continue;
                }
                transfer->url = urls[index];
                transfer->index = index;
                binary_fetch copy = nothing;
                if (!begin_address(transfer, reason, cancelled, &copy) &&
                    curl_multi_add_handle(multi, transfer->curl) == CURLM_OK)
                {
                    busy++;
                    continue;
                }
                release_transfer(transfer);
                if (copy.data || retriedOnce[index])
                {
                    arrived(context, index, copy);
                    continue;
                }
                retriedOnce[index] = true;
                begun[index] = false;
                atomic_fetch_add(retries, 1);
            }
        }
        if (!busy)
            break;

        int running = 0;
        if (curl_multi_perform(multi, &running) != CURLM_OK)
            break;

        bool anyDone = false;
        int queued = 0;
        for (CURLMsg *message = curl_multi_info_read(multi, &queued); message; message = curl_multi_info_read(multi, &queued))
        {
            if (message->msg != CURLMSG_DONE)
                continue;
            anyDone = true;
            CURLcode outcome = message->data.result; /* message itself is gone after the next call */
            transfer_t *transfer = nullptr;
            curl_easy_getinfo(message->easy_handle, CURLINFO_PRIVATE, (char **)&transfer);
            curl_multi_remove_handle(multi, transfer->curl);
            busy--;

            int index = transfer->index;
            site_answer_t answer = end_address(transfer, outcome);
            binary_fetch body = answer.body;
            if (answer.redirect)
            {
                if (follow_redirect(transfer, answer.redirect) && !begin_address(transfer, reason, cancelled, &body) &&
                    curl_multi_add_handle(multi, transfer->curl) == CURLM_OK)
                {
                    busy++;
                    continue;
                }
            }
            else if (answer.status != 200)
            {
                DBJ_FREE(body.data);
                body = nothing;
            }
            release_transfer(transfer);
            if (body.data || retriedOnce[index])
            {
                arrived(context, index, body);
                continue;
            }
            retriedOnce[index] = true;
            begun[index] = false;
            atomic_fetch_add(retries, 1);
        }
        if (!anyDone)
            curl_multi_poll(multi, nullptr, 0, 100, nullptr); /* at most this long in ms, to notice a cancel */
    }

    /* cancelled, or it failed: the rest has nothing */
    for (int i = 0; i < transfers_at_once; i++)
    {
        transfer_t *transfer = &transfers[i];
        if (!transfer->curl)
            continue;
        if (transfer->url)
        {
            curl_multi_remove_handle(multi, transfer->curl);
            arrived(context, transfer->index, nothing);
        }
        release_transfer(transfer);
        curl_easy_cleanup(transfer->curl);
    }
    curl_multi_cleanup(multi);
    for (int i = 0; i < count; i++)
        if (!begun || !begun[i])
            arrived(context, i, nothing);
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
