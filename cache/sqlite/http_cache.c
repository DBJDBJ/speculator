// http_cache.c -- see http_cache.h
#include "http_cache.h"

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include <sqlite3.h>

// ---------------------------------------------------------------- defer
// Native (TS 25755) when the compiler has it switched on, otherwise GCC
// nested functions plus the cleanup attribute. Usage: defer { ... }
#if defined(__STDC_DEFER_TS25755__)
#include <stddefer.h>
#elif defined(__GNUC__) && !defined(__clang__)
#define DEFER_3(F, V)                                    \
    auto void F(int *);                                  \
    [[maybe_unused, gnu::cleanup(F)]] int V = 0;         \
    auto void F([[maybe_unused]] int *defer_unused_)
#define DEFER_2(N) DEFER_3(defer_fn_##N, defer_var_##N)
#define DEFER_1(N) DEFER_2(N)
#define defer DEFER_1(__COUNTER__)
#else
#error "http_cache.c needs GCC, or a compiler with TS 25755 defer enabled"
#endif

// ---------------------------------------------------------------- types
constexpr int    BUSY_TIMEOUT_MS = 500; // longer than this, downloading is quicker
constexpr size_t HASH_HEX_SIZE   = 65; // SHA-256 in hex, plus the terminator

struct http_cache {
    pthread_mutex_t mutex;
    char           *dir;
    sqlite3        *db;
    sqlite3_stmt   *query;
    sqlite3_stmt   *insert;
};

static const char SQL_CREATE[] =
    "CREATE TABLE IF NOT EXISTS items("
    " hash TEXT PRIMARY KEY, etag TEXT, mime_type TEXT,"
    " mtime INTEGER, cache_time INTEGER, max_age INTEGER, size INTEGER);";

static const char SQL_QUERY[] =
    "SELECT etag, mime_type, mtime, cache_time, max_age, size FROM items WHERE hash = ?1;";

static const char SQL_INSERT[] =
    "INSERT OR REPLACE INTO items(hash, etag, mime_type, mtime, cache_time, max_age, size)"
    " VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7);";

// -------------------------------------------------------------- helpers
static http_cache_status fail(const char *what, const char *why)
{
    fprintf(stderr, "http_cache: %s: %s\n", what, why);
    return HTTP_CACHE_ERROR;
}

// printf into a malloc'd string, nullptr on failure
[[gnu::format(printf, 1, 2)]] static char *format(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    const int len = vsnprintf(nullptr, 0, fmt, args);
    va_end(args);
    if (len < 0) return nullptr;

    char *text = malloc((size_t)len + 1);
    if (!text) return nullptr;

    va_start(args, fmt);
    vsnprintf(text, (size_t)len + 1, fmt, args);
    va_end(args);
    return text;
}

static bool is_separator(char c)
{
#ifdef _WIN32
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

static int make_dir(const char *path)
{
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0700);
#endif
}

// mkdir -p. Only the last step decides: a parent such as "G:" or "/home"
// may refuse to be created and still be perfectly usable.
static bool ensure_dir(const char *path)
{
    char *partial = format("%s", path);
    if (!partial) return false;
    defer { free(partial); };

    for (char *p = partial + 1; *partial && *p; ++p) {
        if (!is_separator(*p)) continue;
        const char saved = *p;
        *p = '\0';
        make_dir(partial);
        *p = saved;
    }
    return make_dir(path) == 0 || errno == EEXIST;
}

// ------------------------------------------------- SHA-256 (FIPS 180-4)
static uint32_t rotr(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void sha256_block(uint32_t state[static 8], const unsigned char block[static 64])
{
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    };

    uint32_t w[64];
    for (size_t i = 0; i < 16; ++i)
        w[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 |
               (uint32_t)block[i * 4 + 2] << 8 | (uint32_t)block[i * 4 + 3];
    for (size_t i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t v[8];
    memcpy(v, state, sizeof v);
    for (size_t i = 0; i < 64; ++i) {
        const uint32_t s1 = rotr(v[4], 6) ^ rotr(v[4], 11) ^ rotr(v[4], 25);
        const uint32_t ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
        const uint32_t t1 = v[7] + s1 + ch + K[i] + w[i];
        const uint32_t s0 = rotr(v[0], 2) ^ rotr(v[0], 13) ^ rotr(v[0], 22);
        const uint32_t mj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        memmove(v + 1, v, 7 * sizeof v[0]);
        v[4] += t1;
        v[0] = t1 + s0 + mj;
    }
    for (size_t i = 0; i < 8; ++i) state[i] += v[i];
}

static void hash_uri(const char *uri, char hex[static HASH_HEX_SIZE])
{
    uint32_t state[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                         0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

    const unsigned char *data = (const unsigned char *)uri;
    const size_t len  = strlen(uri);
    const size_t full = len / 64 * 64;
    const size_t rest = len - full;
    for (size_t i = 0; i < full; i += 64) sha256_block(state, data + i);

    unsigned char tail[128] = {};
    memcpy(tail, data + full, rest);
    tail[rest] = 0x80;
    const size_t   tail_len = rest < 56 ? 64 : 128;
    const uint64_t bits     = (uint64_t)len * 8;
    for (size_t i = 0; i < 8; ++i) tail[tail_len - 1 - i] = (unsigned char)(bits >> (8 * i));
    for (size_t i = 0; i < tail_len; i += 64) sha256_block(state, tail + i);

    static const char DIGITS[] = "0123456789abcdef";
    for (size_t i = 0; i < 64; ++i) hex[i] = DIGITS[state[i / 8] >> (28 - 4 * (i % 8)) & 15];
    hex[64] = '\0';
}

// ------------------------------------------------------------------ API
static void close_index(http_cache *cache)
{
    sqlite3_finalize(cache->query); // nullptr is a no-op for all of these
    sqlite3_finalize(cache->insert);
    sqlite3_close(cache->db);
    cache->query  = nullptr;
    cache->insert = nullptr;
    cache->db     = nullptr;
}

// Returns an SQLite result code.
static int open_index(http_cache *cache, const char *db_path)
{
    int result = sqlite3_open(db_path, &cache->db);
    if (result != SQLITE_OK) return result;
    sqlite3_busy_timeout(cache->db, BUSY_TIMEOUT_MS);
    result = sqlite3_exec(cache->db, SQL_CREATE, nullptr, nullptr, nullptr);
    if (result == SQLITE_OK) result = sqlite3_prepare_v2(cache->db, SQL_QUERY, -1, &cache->query, nullptr);
    if (result == SQLITE_OK) result = sqlite3_prepare_v2(cache->db, SQL_INSERT, -1, &cache->insert, nullptr);
    return result;
}

void http_cache_close(http_cache *cache)
{
    if (!cache) return;
    close_index(cache);
    free(cache->dir);
    pthread_mutex_destroy(&cache->mutex);
    free(cache);
}

http_cache_status http_cache_open(const char *cache_dir, http_cache **out)
{
    if (!out) return fail("open", "out is nullptr");
    *out = nullptr;
    if (!cache_dir || !*cache_dir) return fail("open", "no cache directory given");

    http_cache *cache = calloc(1, sizeof *cache);
    if (!cache) return fail("open", "out of memory");
    if (pthread_mutex_init(&cache->mutex, nullptr) != 0) {
        free(cache);
        return fail("open", "cannot create mutex");
    }
    defer { http_cache_close(cache); }; // set to nullptr on success

    if (!ensure_dir(cache_dir)) return fail(cache_dir, strerror(errno));

    cache->dir    = format("%s", cache_dir);
    char *db_path = format("%s/db.sqlite", cache_dir);
    defer { free(db_path); };
    if (!cache->dir || !db_path) return fail("open", "out of memory");

    int result = open_index(cache, db_path);
    if (result == SQLITE_NOTADB || result == SQLITE_CORRUPT) {
        fail(db_path, "damaged, starting a new one");
        close_index(cache);
        unlink(db_path);
        result = open_index(cache, db_path);
    }
    if (result != SQLITE_OK) return fail(db_path, sqlite3_errmsg(cache->db));

    *out  = cache;
    cache = nullptr;
    return HTTP_CACHE_OK;
}

void http_cache_entry_free(http_cache_entry *entry)
{
    if (!entry) return;
    free(entry->body_path);
    free(entry->etag);
    free(entry->mime_type);
    *entry = (http_cache_entry){};
}

// Copies a text column. False only when out of memory; SQL NULL gives nullptr.
static bool copy_text(sqlite3_stmt *stmt, int column, char **out)
{
    *out = nullptr;
    if (sqlite3_column_type(stmt, column) == SQLITE_NULL) return true;
    const unsigned char *text = sqlite3_column_text(stmt, column);
    if (text) *out = format("%s", (const char *)text);
    return *out != nullptr;
}

http_cache_status http_cache_get(http_cache *cache, const char *uri, http_cache_entry *entry)
{
    if (!entry) return fail("get", "entry is nullptr");
    *entry = (http_cache_entry){};
    if (!cache || !uri) return fail("get", "cache or uri is nullptr");

    char hash[HASH_HEX_SIZE];
    hash_uri(uri, hash);

    http_cache_entry found = {};
    defer { http_cache_entry_free(&found); }; // emptied on success

    char *dir = format("%s/%c/%c", cache->dir, hash[0], hash[1]);
    defer { free(dir); };
    if (!dir) return fail("get", "out of memory");
    if (!ensure_dir(dir)) return fail(dir, strerror(errno));

    found.body_path = format("%s/%s", dir, hash);
    if (!found.body_path) return fail("get", "out of memory");

    pthread_mutex_lock(&cache->mutex);
    defer { pthread_mutex_unlock(&cache->mutex); };

    sqlite3_stmt *stmt = cache->query;
    defer {
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
    };

    if (sqlite3_bind_text(stmt, 1, hash, -1, SQLITE_STATIC) != SQLITE_OK)
        return fail("get", sqlite3_errmsg(cache->db));

    http_cache_status status = HTTP_CACHE_MISS;
    switch (sqlite3_step(stmt)) {
    case SQLITE_ROW:
        if (!copy_text(stmt, 0, &found.etag) || !copy_text(stmt, 1, &found.mime_type))
            return fail("get", "out of memory");
        found.mtime      = sqlite3_column_int64(stmt, 2);
        found.cache_time = sqlite3_column_int64(stmt, 3);
        found.max_age    = sqlite3_column_int64(stmt, 4);
        found.size       = sqlite3_column_int64(stmt, 5);
        status           = HTTP_CACHE_HIT;
        break;
    case SQLITE_DONE:
        break;
    default:
        return fail("get", sqlite3_errmsg(cache->db));
    }

    *entry = found;
    found  = (http_cache_entry){};
    return status;
}

// The caller holds the mutex.
static http_cache_status insert_row(http_cache *cache, const char *hash, const http_cache_meta *meta)
{
    sqlite3_stmt *stmt = cache->insert;
    defer {
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
    };

    if (sqlite3_bind_text(stmt, 1, hash, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_bind_text(stmt, 2, meta->etag, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_bind_text(stmt, 3, meta->mime_type, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_bind_int64(stmt, 4, meta->mtime) != SQLITE_OK ||
        sqlite3_bind_int64(stmt, 5, meta->cache_time) != SQLITE_OK ||
        sqlite3_bind_int64(stmt, 6, meta->max_age) != SQLITE_OK ||
        sqlite3_bind_int64(stmt, 7, meta->size) != SQLITE_OK ||
        sqlite3_step(stmt) != SQLITE_DONE)
        return fail("put", sqlite3_errmsg(cache->db));

    return HTTP_CACHE_OK;
}

http_cache_status http_cache_put(http_cache *cache, const char *uri, const http_cache_meta *meta,
                                 const char *new_body, const char *body_path)
{
    if (!cache || !uri || !meta || !new_body || !body_path) return fail("put", "an argument is nullptr");

    char hash[HASH_HEX_SIZE];
    hash_uri(uri, hash);

    pthread_mutex_lock(&cache->mutex);
    defer { pthread_mutex_unlock(&cache->mutex); };

    // The write lock is taken before the file is moved, so that two browsers
    // storing the same address cannot end up with one's file and the other's row.
    if (sqlite3_exec(cache->db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK)
        return fail("put", sqlite3_errmsg(cache->db));
    bool committed = false;
    defer { if (!committed) sqlite3_exec(cache->db, "ROLLBACK;", nullptr, nullptr, nullptr); };

    if (rename(new_body, body_path) != 0) return fail(body_path, strerror(errno));
    if (insert_row(cache, hash, meta) != HTTP_CACHE_OK) return HTTP_CACHE_ERROR;
    if (sqlite3_exec(cache->db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK)
        return fail("put", sqlite3_errmsg(cache->db));
    committed = true;
    return HTTP_CACHE_OK;
}

http_cache_status http_cache_refresh(http_cache *cache, const char *uri, const char *etag,
                                     int64_t cache_time, int64_t max_age)
{
    if (!cache || !uri) return fail("refresh", "cache or uri is nullptr");

    char hash[HASH_HEX_SIZE];
    hash_uri(uri, hash);

    pthread_mutex_lock(&cache->mutex);
    defer { pthread_mutex_unlock(&cache->mutex); };

    sqlite3_stmt *stmt = nullptr;
    defer { sqlite3_finalize(stmt); };
    if (sqlite3_prepare_v2(cache->db,
                           "UPDATE items SET cache_time = ?2, max_age = CASE WHEN ?3 < 0 THEN max_age ELSE ?3 END"
                           " WHERE hash = ?1 AND (?4 IS NULL OR etag IS ?4);",
                           -1, &stmt, nullptr) != SQLITE_OK ||
        sqlite3_bind_text(stmt, 1, hash, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_bind_int64(stmt, 2, cache_time) != SQLITE_OK ||
        sqlite3_bind_int64(stmt, 3, max_age) != SQLITE_OK ||
        sqlite3_bind_text(stmt, 4, etag, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_step(stmt) != SQLITE_DONE)
        return fail("refresh", sqlite3_errmsg(cache->db));
    return HTTP_CACHE_OK;
}

http_cache_status http_cache_remove(http_cache *cache, const char *uri)
{
    if (!cache || !uri) return fail("remove", "cache or uri is nullptr");

    char hash[HASH_HEX_SIZE];
    hash_uri(uri, hash);
    char *body_path = format("%s/%c/%c/%s", cache->dir, hash[0], hash[1], hash);
    if (!body_path) return fail("remove", "out of memory");
    defer { free(body_path); };

    pthread_mutex_lock(&cache->mutex);
    defer { pthread_mutex_unlock(&cache->mutex); };

    sqlite3_stmt *stmt = nullptr;
    defer { sqlite3_finalize(stmt); };
    if (sqlite3_prepare_v2(cache->db, "DELETE FROM items WHERE hash = ?1;", -1, &stmt, nullptr) != SQLITE_OK ||
        sqlite3_bind_text(stmt, 1, hash, -1, SQLITE_STATIC) != SQLITE_OK ||
        sqlite3_step(stmt) != SQLITE_DONE)
        return fail("remove", sqlite3_errmsg(cache->db));
    if (unlink(body_path) != 0 && errno != ENOENT) return fail(body_path, strerror(errno));
    return HTTP_CACHE_OK;
}

// Only what this module made: files in <dir>/<digit>/<digit> named after a hash.
static bool remove_bodies(const char *dir)
{
    static const char DIGITS[] = "0123456789abcdef";
    bool ok = true;
    for (size_t i = 0; i < 256; ++i) {
        char *path = format("%s/%c/%c", dir, DIGITS[i / 16], DIGITS[i % 16]);
        if (!path) return false;
        defer { free(path); };
        DIR *folder = opendir(path);
        if (!folder) continue;
        defer { closedir(folder); };
        for (const struct dirent *file = readdir(folder); file; file = readdir(folder)) {
            if (strspn(file->d_name, DIGITS) < HASH_HEX_SIZE - 1) continue;
            if (unlinkat(dirfd(folder), file->d_name, 0) != 0 && errno != ENOENT) ok = false;
        }
    }
    return ok;
}

http_cache_status http_cache_clear(http_cache *cache)
{
    if (!cache) return fail("clear", "cache is nullptr");

    pthread_mutex_lock(&cache->mutex);
    defer { pthread_mutex_unlock(&cache->mutex); };

    if (sqlite3_exec(cache->db, "DELETE FROM items;", nullptr, nullptr, nullptr) != SQLITE_OK)
        return fail("clear", sqlite3_errmsg(cache->db));
    return remove_bodies(cache->dir) ? HTTP_CACHE_OK : fail("clear", "some files could not be removed");
}

typedef struct {
    char            name[HASH_HEX_SIZE + 8]; // a hash; ".XXXXXX" follows while being written
    int64_t         size;
    struct timespec used;
} body_file;

typedef struct {
    body_file *files;
    size_t     count;
    size_t     capacity;
    int64_t    total;
} body_list;

// Every body in <dir>/<digit>/<digit>, also one that a crash left without a row.
static bool list_bodies(const char *dir, body_list *list)
{
    static const char DIGITS[] = "0123456789abcdef";
    for (size_t i = 0; i < 256; ++i) {
        char *path = format("%s/%c/%c", dir, DIGITS[i / 16], DIGITS[i % 16]);
        if (!path) return false;
        defer { free(path); };
        DIR *folder = opendir(path);
        if (!folder) continue;
        defer { closedir(folder); };
        for (const struct dirent *file = readdir(folder); file; file = readdir(folder)) {
            struct stat about;
            if (strspn(file->d_name, DIGITS) != HASH_HEX_SIZE - 1 ||
                strlen(file->d_name) >= sizeof list->files->name ||
                fstatat(dirfd(folder), file->d_name, &about, 0) != 0) continue;
            if (list->count == list->capacity) {
                const size_t capacity = list->capacity ? list->capacity * 2 : 256;
                body_file *files = realloc(list->files, capacity * sizeof *files);
                if (!files) return false;
                list->files = files;
                list->capacity = capacity;
            }
            body_file *body = &list->files[list->count++];
            *body = (body_file){.size = about.st_size, .used = about.st_mtim};
            strcpy(body->name, file->d_name);
            list->total += about.st_size;
        }
    }
    return true;
}

static int oldest_first(const void *left, const void *right)
{
    const struct timespec one = ((const body_file *)left)->used, two = ((const body_file *)right)->used;
    if (one.tv_sec != two.tv_sec) return one.tv_sec < two.tv_sec ? -1 : 1;
    return (one.tv_nsec > two.tv_nsec) - (one.tv_nsec < two.tv_nsec);
}

http_cache_status http_cache_shrink(http_cache *cache, int64_t above, int64_t down_to, int64_t *left)
{
    if (!cache || !left) return fail("shrink", "an argument is nullptr");

    pthread_mutex_lock(&cache->mutex);
    defer { pthread_mutex_unlock(&cache->mutex); };

    // Another browser cannot store anything until this is done.
    if (sqlite3_exec(cache->db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK)
        return fail("shrink", sqlite3_errmsg(cache->db));
    bool committed = false;
    defer { if (!committed) sqlite3_exec(cache->db, "ROLLBACK;", nullptr, nullptr, nullptr); };

    body_list list = {};
    defer { free(list.files); };
    if (!list_bodies(cache->dir, &list)) return fail("shrink", "out of memory");
    *left = list.total;
    if (list.total <= above) return HTTP_CACHE_OK;

    qsort(list.files, list.count, sizeof *list.files, oldest_first);

    sqlite3_stmt *stmt = nullptr;
    defer { sqlite3_finalize(stmt); };
    if (sqlite3_prepare_v2(cache->db, "DELETE FROM items WHERE hash = ?1;", -1, &stmt, nullptr) != SQLITE_OK)
        return fail("shrink", sqlite3_errmsg(cache->db));

    // If this stops halfway, rows without a file are left: those count as no copy.
    bool ok = true;
    for (size_t i = 0; i < list.count && *left > down_to; ++i) {
        const body_file *body = &list.files[i];
        char *path = format("%s/%c/%c/%s", cache->dir, body->name[0], body->name[1], body->name);
        if (!path) return fail("shrink", "out of memory");
        defer { free(path); };
        if (unlink(path) != 0 && errno != ENOENT) {
            ok = false;
            continue;
        }
        *left -= body->size;
        sqlite3_reset(stmt); // an unfinished one matches no row, and does no harm
        if (sqlite3_bind_text(stmt, 1, body->name, -1, SQLITE_STATIC) != SQLITE_OK ||
            sqlite3_step(stmt) != SQLITE_DONE)
            return fail("shrink", sqlite3_errmsg(cache->db));
    }
    sqlite3_reset(stmt);
    if (sqlite3_exec(cache->db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK)
        return fail("shrink", sqlite3_errmsg(cache->db));
    committed = true;
    return ok ? HTTP_CACHE_OK : fail("shrink", "some files could not be removed");
}
