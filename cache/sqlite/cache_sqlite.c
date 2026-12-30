/* include/cache/cache.h on top of http_cache: an SQLite index, and one file on
   disk for the contents of each copy. The rules on how long a copy is good are
   here; http_cache only stores what it is told. */
#include "cache/cache.h"
#include "http_cache.h"

#include <dbj_defer.h>

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct cache_t
{
    http_cache *index;
    int64_t largest_copy;
};

/* ---- how long a copy is good ---- */

constexpr int64_t longest_lifetime = 10LL * 365 * 24 * 60 * 60;

typedef struct
{
    bool forbidden;  /* no-store */
    int64_t max_age; /* in seconds; -1: the site did not say */
} lifetime_t;

/* Decimal digits only, as headers have them; -1 for anything else. */
[[nodiscard]] static int64_t parse_seconds(const char *text)
{
    int64_t seconds = 0;
    if (*text < '0' || *text > '9')
        return -1;
    for (; *text >= '0' && *text <= '9'; text++)
    {
        seconds = seconds * 10 + (*text - '0');
        if (seconds > longest_lifetime)
            return longest_lifetime;
    }
    return seconds;
}

static const char month_names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
static const char day_names[] = "SunMonTueWedThuFriSat";

/* "Sun, 06 Nov 1994 08:49:37 GMT", the one form sites may send today; 0 for
   anything else. Not strptime(), whose month names follow the user's language. */
[[nodiscard]] static int64_t parse_date(const char *text)
{
    struct tm when = {};
    char month[4] = "";
    if (!text || sscanf(text, "%*3s, %2d %3s %4d %2d:%2d:%2d GMT", &when.tm_mday, month, &when.tm_year,
                        &when.tm_hour, &when.tm_min, &when.tm_sec) != 6 || strlen(month) != 3)
        return 0;
    const char *found = strstr(month_names, month);
    if (!found || (found - month_names) % 3 != 0)
        return 0;
    when.tm_mon = (int)(found - month_names) / 3;
    when.tm_year -= 1900;
    return timegm(&when);
}

/* The reverse of parse_date(). nullptr for 0, or when out of memory. */
[[nodiscard]] static char *format_date(int64_t seconds)
{
    time_t when = seconds;
    struct tm parts;
    char text[64];
    if (seconds == 0 || !gmtime_r(&when, &parts))
        return nullptr;
    snprintf(text, sizeof text, "%.3s, %02d %.3s %04d %02d:%02d:%02d GMT", day_names + 3 * parts.tm_wday,
             parts.tm_mday, month_names + 3 * parts.tm_mon, parts.tm_year + 1900,
             parts.tm_hour, parts.tm_min, parts.tm_sec);
    return strdup(text);
}

[[nodiscard]] static lifetime_t lifetime_of(const cache_headers_t *headers, int64_t now)
{
    lifetime_t life = {.max_age = -1};
    bool always_ask = false;

    for (const char *item = headers->cache_control; item && *item;)
    {
        item += strspn(item, " \t,");
        size_t len = strcspn(item, " \t,=");
        if (len == 8 && strncasecmp(item, "no-store", len) == 0)
            life.forbidden = true;
        else if (len == 8 && strncasecmp(item, "no-cache", len) == 0)
            always_ask = true;
        else if (len == 7 && strncasecmp(item, "max-age", len) == 0 && item[len] == '=')
        {
            const char *value = item + len + 1;
            int64_t seconds = parse_seconds(value + (*value == '"'));
            life.max_age = seconds < 0 ? 0 : seconds;
        }
        item += strcspn(item, ",");
    }

    if (life.max_age < 0 && headers->expires)
    {
        /* An Expires that is no date, often "0", means: already old. */
        int64_t expires = parse_date(headers->expires);
        int64_t sent = parse_date(headers->date);
        int64_t seconds = expires - (sent ? sent : now);
        life.max_age = expires == 0 || seconds < 0 ? 0 : seconds > longest_lifetime ? longest_lifetime : seconds;
    }
    if (always_ask)
        life.max_age = 0;
    return life;
}

/* When the site itself made this response, which a cache on the way may have held. */
[[nodiscard]] static int64_t born(const cache_headers_t *headers, int64_t now)
{
    int64_t age = headers->age ? parse_seconds(headers->age) : 0;
    return now - (age > 0 ? age : 0);
}

/* ---- copies ---- */

/* address without its #fragment, which is never sent to a site. nullptr when it
   is not a web address, or when out of memory. */
[[nodiscard]] static char *key_of(const char *address)
{
    if (!address || (strncasecmp(address, "http://", 7) != 0 && strncasecmp(address, "https://", 8) != 0))
        return nullptr;
    return strndup(address, strcspn(address, "#"));
}

/* bytes is nullptr when the file is missing, or is not the size it should be. */
[[nodiscard]] static cache_copy_t read_copy(const char *path, int64_t size)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return (cache_copy_t){};
    defer { fclose(file); }

    unsigned char *bytes = malloc((size_t)size + 1);
    if (!bytes)
        return (cache_copy_t){};
    if (fread(bytes, 1, (size_t)size, file) != (size_t)size || fgetc(file) != EOF)
    {
        free(bytes);
        return (cache_copy_t){};
    }
    bytes[size] = '\0';
    return (cache_copy_t){.bytes = bytes, .size = (size_t)size};
}

/* On disk for certain before it returns true: the index must never name a file
   that a power cut can still take away. */
[[nodiscard]] static bool write_all(int file, size_t size, const unsigned char bytes[static size])
{
    while (size > 0)
    {
        ssize_t written = write(file, bytes, size);
        if (written <= 0)
            return false;
        bytes += written;
        size -= (size_t)written;
    }
    return fdatasync(file) == 0;
}

/* ---- the interface ---- */

cache_t *cache_open(const char *folder, int64_t limit_bytes)
{
    if (!folder || limit_bytes <= 0)
        return nullptr;
    cache_t *cache = calloc(1, sizeof *cache);
    if (!cache)
        return nullptr;
    cache->largest_copy = limit_bytes / 8;
    if (http_cache_open(folder, &cache->index) != HTTP_CACHE_OK)
    {
        free(cache);
        return nullptr;
    }
    return cache;
}

void cache_close(cache_t *cache)
{
    if (!cache)
        return;
    http_cache_close(cache->index);
    free(cache);
}

cache_found_t cache_find(cache_t *cache, const char *address, cache_reason_t reason)
{
    constexpr cache_found_t none = {.tag = CACHE_NO_COPY};
    char *key = key_of(address);
    if (!cache || !key)
    {
        free(key);
        return none;
    }
    defer { free(key); }

    http_cache_entry entry;
    http_cache_status status = http_cache_get(cache->index, key, &entry);
    defer { http_cache_entry_free(&entry); }
    if (status != HTTP_CACHE_HIT)
        return none;

    int64_t age = time(nullptr) - entry.cache_time;
    bool good = false;
    switch (reason)
    {
    case CACHE_VISIT:
        good = age >= 0 && age < entry.max_age; /* below 0: the clock was set back */
        break;
    case CACHE_HISTORY:
        good = true;
        break;
    case CACHE_RELOAD:
        break;
    }
    if (!good && !entry.etag && entry.mtime == 0)
        return none; /* nothing to ask the site with: it has to be downloaded */

    cache_copy_t copy = read_copy(entry.body_path, entry.size);
    if (!copy.bytes)
        return none;
    /* The file's time says when it was last used, for cache_prune(). If it cannot
       be set, the copy is merely dropped sooner. */
    (void)utimensat(AT_FDCWD, entry.body_path, nullptr, 0);
    if (good)
        return (cache_found_t){.tag = CACHE_GOOD, .good = copy};

    cache_found_t found = {.tag = CACHE_MAY_BE_OLD,
                           .may_be_old = {.copy = copy, .etag = entry.etag, .last_modified = format_date(entry.mtime)}};
    entry.etag = nullptr; /* handed over */
    return found;
}

void cache_found_release(cache_found_t *found)
{
    if (!found)
        return;
    switch (found->tag)
    {
    case CACHE_NO_COPY:
        break;
    case CACHE_GOOD:
        free(found->good.bytes);
        break;
    case CACHE_MAY_BE_OLD:
        free(found->may_be_old.copy.bytes);
        free(found->may_be_old.etag);
        free(found->may_be_old.last_modified);
        break;
    }
    *found = (cache_found_t){.tag = CACHE_NO_COPY};
}

cache_kept_t cache_keep(cache_t *cache, const char *address, const cache_headers_t *headers,
                        size_t size, const unsigned char bytes[static size])
{
    char *key = key_of(address);
    defer { free(key); }
    if (!cache || !key || !headers)
        return CACHE_REFUSED;

    int64_t now = time(nullptr);
    lifetime_t life = lifetime_of(headers, now);
    if (life.forbidden || size > (size_t)cache->largest_copy)
    {
        /* what was kept before is not what the site has now */
        return http_cache_remove(cache->index, key) == HTTP_CACHE_OK ? CACHE_REFUSED : CACHE_FAILED;
    }

    http_cache_entry entry;
    http_cache_status status = http_cache_get(cache->index, key, &entry);
    defer { http_cache_entry_free(&entry); }
    if (status == HTTP_CACHE_ERROR)
        return CACHE_FAILED;

    /* written beside its final place first, so it is never seen half done */
    size_t pathSize = strlen(entry.body_path) + sizeof ".XXXXXX";
    char *newPath = malloc(pathSize);
    if (!newPath)
        return CACHE_FAILED;
    defer { free(newPath); }
    snprintf(newPath, pathSize, "%s.XXXXXX", entry.body_path);
    int file = mkstemp(newPath);
    if (file < 0)
        return CACHE_FAILED;
    bool kept = false;
    defer { if (!kept) unlink(newPath); }

    bool written = write_all(file, size, bytes);
    if (close(file) != 0 || !written)
        return CACHE_FAILED;

    http_cache_meta meta = {.etag = headers->etag,
                            .mtime = parse_date(headers->last_modified),
                            .cache_time = born(headers, now),
                            .max_age = life.max_age < 0 ? 0 : life.max_age,
                            .size = (int64_t)size};
    kept = http_cache_put(cache->index, key, &meta, newPath, entry.body_path) == HTTP_CACHE_OK;
    return kept ? CACHE_KEPT : CACHE_FAILED;
}

void cache_not_changed(cache_t *cache, const char *address, const cache_headers_t *headers)
{
    char *key = key_of(address);
    defer { free(key); }
    if (!cache || !key || !headers)
        return;

    int64_t now = time(nullptr);
    lifetime_t life = lifetime_of(headers, now);
    /* If either fails, the copy merely stays old, and the site is asked again. */
    if (life.forbidden)
        (void)http_cache_remove(cache->index, key);
    else
        (void)http_cache_refresh(cache->index, key, headers->etag, born(headers, now), life.max_age);
}

int cache_prune(cache_t *cache, size_t max_allowed_size)
{
    if (!cache)
        return cache_prune_error;
    int64_t limit = max_allowed_size > INT64_MAX ? INT64_MAX : (int64_t)max_allowed_size;
    int64_t nearly_full = limit - limit / 10;
    int64_t left = 0;
    if (http_cache_shrink(cache->index, limit, nearly_full, &left) != HTTP_CACHE_OK)
        return cache_prune_error;
    return left > nearly_full ? cache_prune_warning : cache_prune_ok;
}

bool cache_empty(cache_t *cache)
{
    return cache && http_cache_clear(cache->index) == HTTP_CACHE_OK;
}
