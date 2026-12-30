# http_cache

Metadata index for an HTTP(S) response cache. C23, SQLite, no other dependency.

```
  your code -----> HTTPS client (you supply it, e.g. libcurl)
      |
      |  get / put                       read / write
      +-----------> http_cache               |
      |                 |                    |
      |                 v                    |
      |            db.sqlite                 |
      |       (etag, times, type)            |
      |                                      v
      +------------------------------> body files
                                 <cache_dir>/b/a/ba78...
```

SQLite holds the metadata. Plain files hold the bodies.
The module gives you the body file path; you read and write that file.

## Files

| File | Purpose |
|---|---|
| `http_cache.h` | API |
| `http_cache.c` | Implementation, including SHA-256 and the `defer` fallback |
| `test_http_cache.c` | Self-test |

## Build

Add `http_cache.h` and `http_cache.c` to your project. Link SQLite and pthread.

Needs GCC 13 or later. GCC 13 spells the option `-std=c2x`; later versions accept `-std=c23`.

Linux (Debian, Ubuntu):

```sh
sudo apt install gcc libsqlite3-dev
gcc -std=c23 -Wall -Wextra http_cache.c test_http_cache.c -o test_http_cache -lsqlite3 -pthread
./test_http_cache /tmp/http_cache_test
```

Windows (MSYS2, UCRT64 shell):

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sqlite3
gcc -std=c23 -Wall -Wextra http_cache.c test_http_cache.c -o test_http_cache.exe -lsqlite3 -pthread
./test_http_cache.exe C:/Temp/http_cache_test
```

The test needs a directory that does not exist yet, or is empty. It prints `all tests passed`.

`defer`: if the compiler defines `__STDC_DEFER_TS25755__`, the native one is used.
Otherwise a macro built on GCC nested functions replaces it. Clang works only with native `defer`.

## API

| Function | Returns | Purpose |
|---|---|---|
| `http_cache_open(dir, &cache)` | `OK`, `ERROR` | Create or open the cache |
| `http_cache_get(cache, uri, &entry)` | `HIT`, `MISS`, `ERROR` | Read the metadata and the body path |
| `http_cache_put(cache, uri, &meta)` | `OK`, `ERROR` | Insert or replace the metadata |
| `http_cache_entry_free(&entry)` | | Free what `get` returned |
| `http_cache_close(cache)` | | Close everything |

Return values carry the prefix `HTTP_CACHE_`. Error details go to stderr.

- `get` sets `entry.body_path` on both `HIT` and `MISS`, and its directory exists.
- `etag` and `mime_type` may be `nullptr`.
- Times are Unix seconds, `max_age` is seconds. The module stores them and does not interpret them.

## Use

The calling sequence for one URI:

1. `http_cache_get`.
2. `HIT`, and `now - cache_time < max_age`: read the body file. Done.
3. `HIT`, but stale: send the request with `If-None-Match: <etag>`, or `If-Modified-Since` built from `mtime`.
   - `304`: the body file is still valid. `put` the metadata with a new `cache_time`.
   - `200`: as in step 4.
4. `MISS`: send the request. On `200`, write the body file, then `put` the metadata.
5. `http_cache_entry_free`.

Example:

```c
#include "http_cache.h"

#include <stdio.h>
#include <time.h>

int main(void)
{
    const char *uri = "https://example.com/";

    http_cache *cache = nullptr;
    if (http_cache_open("/tmp/my_cache", &cache) != HTTP_CACHE_OK) return 1;

    http_cache_entry  entry;
    const int64_t     now    = time(nullptr);
    http_cache_status status = http_cache_get(cache, uri, &entry);

    if (status == HTTP_CACHE_HIT && now - entry.cache_time < entry.max_age) {
        printf("fresh, read %s\n", entry.body_path);
    } else if (status != HTTP_CACHE_ERROR) {
        // Your HTTPS request goes here. Write the body to entry.body_path,
        // then record the metadata from the response headers:
        const http_cache_meta meta = {
            .etag       = "\"abc123\"",
            .mime_type  = "text/html",
            .cache_time = now,
            .max_age    = 3600,
        };
        if (http_cache_put(cache, uri, &meta) == HTTP_CACHE_OK)
            printf("stored, body belongs in %s\n", entry.body_path);
    }

    http_cache_entry_free(&entry);
    http_cache_close(cache);
}
```

## Rules for the caller

- Write the body to a temporary file in the same directory, rename it to `body_path`, then call `put`.
  Otherwise a crash or a second reader can meet a half-written body.
  On Windows `rename` does not replace an existing file; use `MoveFileExA` with `MOVEFILE_REPLACE_EXISTING`.
- A `HIT` does not prove the body file exists. If it cannot be opened, treat it as a `MISS`.
- Do not store responses marked `Cache-Control: no-store`, or `private` ones in a cache shared between users.
- One `http_cache *` may be shared between threads. Close it only after they have finished.
- Several processes may use the same directory. A locked database is retried for 5 seconds, then the call returns `ERROR`.

## Limits

- The key is the exact URI (SHA-256). `Vary`, request method and request headers are not part of it.
- Nothing is ever evicted. To clear the cache, close it and delete its directory.
- On Windows, keep the cache path in ASCII: the C runtime and SQLite disagree on the encoding of anything else.

## Origin

The design (SQLite metadata, body files in hashed directories) follows the HTTP cache
of [Gmerlin](https://github.com/bplaum), which is licensed GPL v2 or later.
