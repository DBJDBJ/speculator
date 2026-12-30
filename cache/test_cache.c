/* Tests for any library that implements include/cache/cache.h. Knows nothing
   of what is behind it. Usage: test_cache <folder that does not exist yet> */
#include "cache/cache.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define CHECK(X)                                                      \
    do                                                                \
    {                                                                 \
        if (!(X))                                                     \
        {                                                             \
            fprintf(stderr, "FAILED %s:%d: %s\n", __func__, __LINE__, #X); \
            exit(EXIT_FAILURE);                                       \
        }                                                             \
    } while (false)

static const char *folder;
constexpr int64_t limit = 8 * 1024 * 1024;

[[nodiscard]] static cache_kept_t keep(cache_t *cache, const char *address, cache_headers_t headers, const char *text)
{
    return cache_keep(cache, address, &headers, strlen(text), (const unsigned char *)text);
}

/* The answer's tag; also checks that a copy, if there is one, is text. */
[[nodiscard]] static cache_answer_t ask(cache_t *cache, const char *address, cache_reason_t reason, const char *text)
{
    cache_found_t found = cache_find(cache, address, reason);
    cache_answer_t tag = found.tag;
    switch (found.tag)
    {
    case CACHE_NO_COPY:
        break;
    case CACHE_GOOD:
        CHECK(found.good.size == strlen(text) && strcmp((char *)found.good.bytes, text) == 0);
        break;
    case CACHE_MAY_BE_OLD:
        CHECK(found.may_be_old.copy.size == strlen(text) && strcmp((char *)found.may_be_old.copy.bytes, text) == 0);
        CHECK(found.may_be_old.etag || found.may_be_old.last_modified);
        break;
    }
    cache_found_release(&found);
    CHECK(found.tag == CACHE_NO_COPY);
    return tag;
}

static void test_answers(cache_t *cache)
{
    const char *page = "https://a.test/page";
    CHECK(ask(cache, page, CACHE_VISIT, "") == CACHE_NO_COPY);
    CHECK(ask(cache, page, CACHE_HISTORY, "") == CACHE_NO_COPY);

    CHECK(keep(cache, page, (cache_headers_t){.cache_control = "public, Max-Age=600", .etag = "\"1\""}, "one") == CACHE_KEPT);
    CHECK(ask(cache, page, CACHE_VISIT, "one") == CACHE_GOOD);
    CHECK(ask(cache, page, CACHE_HISTORY, "one") == CACHE_GOOD);
    CHECK(ask(cache, page, CACHE_RELOAD, "one") == CACHE_MAY_BE_OLD);
    CHECK(ask(cache, "https://a.test/page#part", CACHE_VISIT, "one") == CACHE_GOOD);
    CHECK(ask(cache, "https://a.test/page?x=1", CACHE_VISIT, "") == CACHE_NO_COPY);

    /* a new copy takes the place of the earlier one */
    CHECK(keep(cache, page, (cache_headers_t){.cache_control = "max-age=600"}, "two, longer") == CACHE_KEPT);
    CHECK(ask(cache, page, CACHE_VISIT, "two, longer") == CACHE_GOOD);
    /* nothing to ask the site with */
    CHECK(ask(cache, page, CACHE_RELOAD, "") == CACHE_NO_COPY);
}

static void test_lifetimes(cache_t *cache)
{
    static const struct
    {
        cache_headers_t headers;
        cache_answer_t answer;
    } cases[] = {
        {{.etag = "e"}, CACHE_MAY_BE_OLD}, /* the site did not say */
        {{.etag = "e", .cache_control = "max-age=100", .age = "99999"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .cache_control = "max-age=100", .age = "10"}, CACHE_GOOD},
        {{.etag = "e", .cache_control = "max-age=0"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .cache_control = "max-age=nonsense"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .cache_control = "max-age=99999999999999999999999"}, CACHE_GOOD},
        {{.etag = "e", .cache_control = "private,max-age=\"60\""}, CACHE_GOOD},
        {{.etag = "e", .cache_control = "max-age=600, no-cache"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .cache_control = "x-max-age=600"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .date = "Sun, 06 Nov 1994 08:49:37 GMT", .expires = "Sun, 06 Nov 1994 09:49:37 GMT"}, CACHE_GOOD},
        {{.etag = "e", .date = "Sun, 06 Nov 1994 08:49:37 GMT", .expires = "Sun, 06 Nov 1994 07:49:37 GMT"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .expires = "Sun, 06 Nov 1994 09:49:37 GMT"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .expires = "0"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .cache_control = "max-age=0", .expires = "Fri, 01 Jan 2100 00:00:00 GMT"}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .cache_control = ""}, CACHE_MAY_BE_OLD},
        {{.etag = "e", .cache_control = " , ,"}, CACHE_MAY_BE_OLD},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++)
    {
        CHECK(keep(cache, "https://a.test/life", cases[i].headers, "x") == CACHE_KEPT);
        cache_answer_t answer = ask(cache, "https://a.test/life", CACHE_VISIT, "x");
        if (answer != cases[i].answer)
        {
            fprintf(stderr, "FAILED %s: case %zu\n", __func__, i);
            exit(EXIT_FAILURE);
        }
        CHECK(ask(cache, "https://a.test/life", CACHE_HISTORY, "x") == CACHE_GOOD);
    }
}

static void test_what_to_ask_with(cache_t *cache)
{
    const char *date = "Sun, 06 Nov 1994 08:49:37 GMT";
    CHECK(keep(cache, "https://a.test/v", (cache_headers_t){.etag = "W/\"é, 1\"", .last_modified = date}, "x") == CACHE_KEPT);
    cache_found_t found = cache_find(cache, "https://a.test/v", CACHE_VISIT);
    CHECK(found.tag == CACHE_MAY_BE_OLD);
    CHECK(strcmp(found.may_be_old.etag, "W/\"é, 1\"") == 0);
    CHECK(strcmp(found.may_be_old.last_modified, date) == 0);
    cache_found_release(&found);

    CHECK(keep(cache, "https://a.test/v", (cache_headers_t){.last_modified = date}, "x") == CACHE_KEPT);
    found = cache_find(cache, "https://a.test/v", CACHE_VISIT);
    CHECK(found.tag == CACHE_MAY_BE_OLD && !found.may_be_old.etag && found.may_be_old.last_modified);
    cache_found_release(&found);
}

static void test_not_changed(cache_t *cache)
{
    const char *page = "https://a.test/304";
    CHECK(keep(cache, page, (cache_headers_t){.cache_control = "max-age=100", .age = "500", .etag = "a"}, "x") == CACHE_KEPT);
    CHECK(ask(cache, page, CACHE_VISIT, "x") == CACHE_MAY_BE_OLD);
    cache_not_changed(cache, page, &(cache_headers_t){.etag = "other"}); /* about another copy */
    CHECK(ask(cache, page, CACHE_VISIT, "x") == CACHE_MAY_BE_OLD);
    cache_not_changed(cache, page, &(cache_headers_t){.etag = "a"}); /* says nothing new: 100 again */
    CHECK(ask(cache, page, CACHE_VISIT, "x") == CACHE_GOOD);
    cache_not_changed(cache, page, &(cache_headers_t){.cache_control = "max-age=0"});
    CHECK(ask(cache, page, CACHE_VISIT, "x") == CACHE_MAY_BE_OLD);
    cache_not_changed(cache, page, &(cache_headers_t){.cache_control = "no-store"});
    CHECK(ask(cache, page, CACHE_HISTORY, "") == CACHE_NO_COPY);
    cache_not_changed(cache, "https://a.test/never", &(cache_headers_t){});
    CHECK(ask(cache, "https://a.test/never", CACHE_HISTORY, "") == CACHE_NO_COPY);
}

static void test_refused(cache_t *cache)
{
    const char *page = "https://a.test/secret";
    CHECK(keep(cache, page, (cache_headers_t){.cache_control = "max-age=600"}, "x") == CACHE_KEPT);
    CHECK(keep(cache, page, (cache_headers_t){.cache_control = "max-age=600, No-Store"}, "y") == CACHE_REFUSED);
    CHECK(ask(cache, page, CACHE_HISTORY, "") == CACHE_NO_COPY); /* the earlier copy is gone too */
    CHECK(keep(cache, "file://pages/chapter.html", (cache_headers_t){.cache_control = "max-age=600"}, "x") == CACHE_REFUSED);
    CHECK(keep(cache, "", (cache_headers_t){}, "x") == CACHE_REFUSED);

    size_t size = limit / 8 + 1;
    unsigned char *large = calloc(size, 1);
    CHECK(large);
    CHECK(cache_keep(cache, page, &(cache_headers_t){}, size, large) == CACHE_REFUSED);
    CHECK(cache_keep(cache, page, &(cache_headers_t){.cache_control = "max-age=9"}, size - 1, large) == CACHE_KEPT);
    cache_found_t found = cache_find(cache, page, CACHE_VISIT);
    CHECK(found.tag == CACHE_GOOD && found.good.size == size - 1 && memcmp(found.good.bytes, large, size - 1) == 0);
    cache_found_release(&found);
    free(large);
}

static void test_any_bytes(cache_t *cache)
{
    unsigned char bytes[256];
    for (int i = 0; i < 256; i++)
        bytes[i] = (unsigned char)i;
    const cache_headers_t headers = {.cache_control = "max-age=600"};
    CHECK(cache_keep(cache, "http://a.test/bytes", &headers, sizeof bytes, bytes) == CACHE_KEPT);
    cache_found_t found = cache_find(cache, "http://a.test/bytes", CACHE_VISIT);
    CHECK(found.tag == CACHE_GOOD && found.good.size == 256 && memcmp(found.good.bytes, bytes, 256) == 0);
    CHECK(found.good.bytes[256] == '\0');
    cache_found_release(&found);
    CHECK(keep(cache, "http://a.test/nothing", headers, "") == CACHE_KEPT);
    CHECK(ask(cache, "http://a.test/nothing", CACHE_VISIT, "") == CACHE_GOOD);
}

/* Every copy says in its etag what its contents must be: the two must never mix. */
static void *worker(void *arg)
{
    cache_t *cache = arg;
    unsigned seed = (unsigned)(uintptr_t)&seed;
    for (int i = 0; i < 60; i++)
    {
        char address[64], text[32];
        snprintf(address, sizeof address, "https://a.test/shared/%d", rand_r(&seed) % 3);
        snprintf(text, sizeof text, "%0*d", 1 + rand_r(&seed) % 20, rand_r(&seed) % 10);
        CHECK(keep(cache, address, (cache_headers_t){.etag = text}, text) == CACHE_KEPT);
        cache_found_t found = cache_find(cache, address, CACHE_RELOAD);
        /* another thread may replace it between the two; then there is no copy, never a wrong one */
        if (found.tag == CACHE_MAY_BE_OLD)
            CHECK(found.may_be_old.copy.size == strlen((char *)found.may_be_old.copy.bytes));
        cache_found_release(&found);
    }
    return nullptr;
}

static void test_threads(cache_t *cache)
{
    cache_t *second = cache_open(folder, limit); /* as another running browser would */
    CHECK(second);
    pthread_t threads[4];
    for (int i = 0; i < 4; i++)
        CHECK(pthread_create(&threads[i], nullptr, worker, i % 2 ? second : cache) == 0);
    for (int i = 0; i < 4; i++)
        pthread_join(threads[i], nullptr);
    for (int i = 0; i < 3; i++)
    {
        char address[64];
        snprintf(address, sizeof address, "https://a.test/shared/%d", i);
        cache_found_t found = cache_find(cache, address, CACHE_RELOAD);
        CHECK(found.tag == CACHE_MAY_BE_OLD);
        CHECK(strcmp(found.may_be_old.etag, (char *)found.may_be_old.copy.bytes) == 0);
        cache_found_release(&found);
    }
    cache_close(second);
}

static void test_reopen_and_empty(cache_t **cache)
{
    const char *page = "https://a.test/kept";
    const cache_headers_t headers = {.cache_control = "max-age=600"};
    CHECK(keep(*cache, page, headers, "x") == CACHE_KEPT);
    cache_close(*cache);
    *cache = cache_open(folder, limit);
    CHECK(*cache);
    CHECK(ask(*cache, page, CACHE_VISIT, "x") == CACHE_GOOD);

    CHECK(cache_empty(*cache));
    CHECK(ask(*cache, page, CACHE_HISTORY, "") == CACHE_NO_COPY);
    CHECK(keep(*cache, page, headers, "y") == CACHE_KEPT);
    CHECK(ask(*cache, page, CACHE_VISIT, "y") == CACHE_GOOD);
}

static void test_prune(cache_t *cache)
{
    static const char *const pages[] = {"https://a.test/p0", "https://a.test/p1", "https://a.test/p2", "https://a.test/p3"};
    const cache_headers_t headers = {.cache_control = "max-age=600"};
    const struct timespec pause = {.tv_nsec = 20'000'000}; /* so that no two are used at the same time */
    char text[101];
    memset(text, 'x', 100);
    text[100] = '\0';

    CHECK(cache_prune(nullptr, 1000) == cache_prune_error);
    CHECK(cache_empty(cache));
    CHECK(cache_prune(cache, 1000) == cache_prune_ok);
    CHECK(cache_prune(cache, 0) == cache_prune_ok);
    for (int i = 0; i < 4; i++)
    {
        CHECK(keep(cache, pages[i], headers, text) == CACHE_KEPT);
        nanosleep(&pause, nullptr);
    }
    CHECK(ask(cache, pages[0], CACHE_VISIT, text) == CACHE_GOOD); /* so the second is now unused the longest */

    CHECK(cache_prune(cache, SIZE_MAX) == cache_prune_ok);
    CHECK(cache_prune(cache, 1000) == cache_prune_ok);
    CHECK(cache_prune(cache, 420) == cache_prune_warning);
    CHECK(cache_prune(cache, 400) == cache_prune_warning); /* at the limit is not above it */
    CHECK(cache_prune(cache, 350) == cache_prune_ok);
    CHECK(ask(cache, pages[1], CACHE_HISTORY, "") == CACHE_NO_COPY);
    CHECK(ask(cache, pages[0], CACHE_VISIT, text) == CACHE_GOOD);
    CHECK(ask(cache, pages[2], CACHE_VISIT, text) == CACHE_GOOD);
    CHECK(ask(cache, pages[3], CACHE_VISIT, text) == CACHE_GOOD);

    CHECK(cache_prune(cache, 0) == cache_prune_ok);
    for (int i = 0; i < 4; i++)
        CHECK(ask(cache, pages[i], CACHE_HISTORY, "") == CACHE_NO_COPY);
    CHECK(keep(cache, pages[1], headers, text) == CACHE_KEPT);
    CHECK(ask(cache, pages[1], CACHE_VISIT, text) == CACHE_GOOD);
}

/* Overwrites every file directly in folder, whatever they are for. */
static void test_damaged(cache_t **cache)
{
    cache_close(*cache);
    DIR *files = opendir(folder);
    CHECK(files);
    for (const struct dirent *file = readdir(files); file; file = readdir(files))
    {
        char path[4096];
        struct stat about;
        snprintf(path, sizeof path, "%s/%s", folder, file->d_name);
        if (stat(path, &about) != 0 || !S_ISREG(about.st_mode))
            continue;
        FILE *out = fopen(path, "wb");
        CHECK(out);
        for (int i = 0; i < 1000; i++)
            fputs("not what was here ", out);
        fclose(out);
    }
    closedir(files);
    *cache = cache_open(folder, limit);
    CHECK(*cache);
    CHECK(keep(*cache, "https://a.test/after", (cache_headers_t){.cache_control = "max-age=600"}, "x") == CACHE_KEPT);
    CHECK(ask(*cache, "https://a.test/after", CACHE_VISIT, "x") == CACHE_GOOD);
}

static void test_cannot_open(void)
{
    CHECK(cache_open(nullptr, limit) == nullptr);
    CHECK(cache_open("/proc/no/such/folder", limit) == nullptr);
    CHECK(cache_open(folder, 0) == nullptr);
    cache_close(nullptr);
}

int main(int argc, char *argv[static argc + 1])
{
    if (argc != 2)
    {
        fprintf(stderr, "usage: %s <folder that does not exist yet>\n", argv[0]);
        return EXIT_FAILURE;
    }
    folder = argv[1];
    cache_t *cache = cache_open(folder, limit);
    CHECK(cache);
    test_answers(cache);
    test_lifetimes(cache);
    test_what_to_ask_with(cache);
    test_not_changed(cache);
    test_refused(cache);
    test_any_bytes(cache);
    test_threads(cache);
    test_reopen_and_empty(&cache);
    test_prune(cache);
    test_damaged(&cache);
    cache_close(cache);
    test_cannot_open();
    puts("cache: all tests passed");
}
