// test_http_cache.c -- usage: test_http_cache <new empty directory>
#include "http_cache.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(X)                                                       \
    do {                                                               \
        if (!(X)) {                                                    \
            fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #X);     \
            exit(EXIT_FAILURE);                                        \
        }                                                              \
    } while (false)

static void *worker(void *arg)
{
    http_cache *cache = arg;
    for (int i = 0; i < 100; ++i) {
        char uri[64];
        snprintf(uri, sizeof uri, "https://example.com/%d", i % 10);
        CHECK(http_cache_put(cache, uri, &(http_cache_meta){.etag = "x", .max_age = 1}) == HTTP_CACHE_OK);
        http_cache_entry e;
        CHECK(http_cache_get(cache, uri, &e) == HTTP_CACHE_HIT);
        CHECK(strcmp(e.etag, "x") == 0);
        http_cache_entry_free(&e);
    }
    return nullptr;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <new empty directory>\n", argv[0]);
        return EXIT_FAILURE;
    }

    http_cache      *cache = nullptr;
    http_cache_entry e;

    // open, miss
    CHECK(http_cache_open(argv[1], &cache) == HTTP_CACHE_OK);
    CHECK(http_cache_get(cache, "abc", &e) == HTTP_CACHE_MISS);
    CHECK(e.etag == nullptr);
    // published SHA-256 test vector for "abc"
    CHECK(strstr(e.body_path, "/b/a/ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    FILE *body = fopen(e.body_path, "wb"); // the directory must exist
    CHECK(body);
    fclose(body);
    http_cache_entry_free(&e);

    // 56 characters: padding spills into a second block
    CHECK(http_cache_get(cache, "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", &e) == HTTP_CACHE_MISS);
    CHECK(strstr(e.body_path, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    http_cache_entry_free(&e);

    // put, close, reopen, hit
    const http_cache_meta meta = {.etag = "\"v1\"", .mime_type = "text/html",
                                  .mtime = 1, .cache_time = 5'000'000'000, .max_age = 3};
    CHECK(http_cache_put(cache, "abc", &meta) == HTTP_CACHE_OK);
    http_cache_close(cache);
    CHECK(http_cache_open(argv[1], &cache) == HTTP_CACHE_OK);
    CHECK(http_cache_get(cache, "abc", &e) == HTTP_CACHE_HIT);
    CHECK(strcmp(e.etag, "\"v1\"") == 0 && strcmp(e.mime_type, "text/html") == 0);
    CHECK(e.mtime == 1 && e.cache_time == 5'000'000'000 && e.max_age == 3);
    http_cache_entry_free(&e);

    // replace, with null strings
    CHECK(http_cache_put(cache, "abc", &(http_cache_meta){.max_age = 9}) == HTTP_CACHE_OK);
    CHECK(http_cache_get(cache, "abc", &e) == HTTP_CACHE_HIT);
    CHECK(!e.etag && !e.mime_type && e.max_age == 9);
    http_cache_entry_free(&e);

    // threads
    pthread_t threads[4];
    for (int i = 0; i < 4; ++i) CHECK(pthread_create(&threads[i], nullptr, worker, cache) == 0);
    for (int i = 0; i < 4; ++i) pthread_join(threads[i], nullptr);
    http_cache_close(cache);

    // failed open returns, does not hang: db.sqlite is a file, not a directory
    char bad[4096];
    snprintf(bad, sizeof bad, "%s/db.sqlite/x", argv[1]);
    fputs("one error message is expected here -> ", stderr);
    CHECK(http_cache_open(bad, &cache) == HTTP_CACHE_ERROR);
    CHECK(cache == nullptr);

    puts("all tests passed");
}
