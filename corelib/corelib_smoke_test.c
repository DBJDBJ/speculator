/*
    2026JUL13       (c) dbj@dbj.org

    Smoke test for corelib/dbj_defer.h, corelib/dbj_result.h,
    corelib/dbj_log.h, corelib/dbj_macros.h and
    corelib/dbj_clintro.h -- confirms the five compose: a CLI intro
    banner, a factory method returning a DBJ_MAKERESULT-generated
    tagged union, logged with DBJ_LOG, with defer used for the
    obligatory cleanup-on-scope-exit demonstration, and DBJ_LOOP used to
    drive the demonstration N times. The actual pass/fail checking is
    done by corelib/third_party/tau's TEST()/REQUIRE/CHECK macros.

    Build (GCC 15+ required, see dbj_required_compile_time.h):
        gcc -std=c23 -Wall -Wextra -Wswitch -Werror -pthread -I. -Imem -Ithird_party/tau -o corelib_smoke_test.exe corelib_smoke_test.c mem/dbj_alloc.c third_party/tlsf/tlsf.c
*/

// -std=c23 is strict ISO C, which hides glibc's readlink() by default;
// this must come before any system header pulls in <features.h>.
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include <dbj_required_compile_time.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <time.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <dbj_defer.h>
#define DBJ_LOG_IMPLEMENTATION
#include <dbj_log.h>
#include <dbj_macros.h>
#include <dbj_clintro.h>
#include <dbj_str.h>

#define DBJ_INIFILE_IMPLEMENTATION
#include <third_party/inifile/inifile.h>

// TAU owns main(); the banner/demo below runs first via a constructor
// function, the same pre-main mechanism TAU itself uses to register tests.
#include <tau/tau.h>
TAU_MAIN()

typedef struct {
    int  id;
    char name[64];
} Widget;

typedef struct {
    int  id;
    char name[64];
} Midget;

#include <dbj_result.h>

#include <dbj_alloc.h>

// -----------------------------------------------------------------------------
DBJ_MAKERESULT_DECL(Widget, Widget);
DBJ_MAKERESULT_DECL(Midget, Midget);

// -----------------------------------------------------------------------------
static WidgetResult make_widget(int id, const char name[static 1]) {
    if (id < 0)
        return DBJ_RESULT_ERR(Widget, DBJ_ERR_USER, __func__, "negative id");

    Widget w = {.id = id};
    snprintf(w.name, sizeof w.name, "%s", name);
    return DBJ_RESULT_OK(Widget, w);
}
// -----------------------------------------------------------------------------
static MidgetResult make_midget(int id, const char name[static 1]) {
    if (id < 0)
        return DBJ_RESULT_ERR(Midget, DBJ_ERR_USER, __func__, "negative id");

    Midget m = {.id = id};
    snprintf(m.name, sizeof m.name, "%s", name);
    return DBJ_RESULT_OK(Midget, m);
}

// -----------------------------------------------------------------------------
TEST(Widget, make_widget_ok) {
    WidgetResult r = make_widget(1, "gizmo");
    REQUIRE_EQ(r.tag, DBJ_RESULT_OK);
    CHECK_EQ(r.ok.my_value.id, 1);
    CHECK_STREQ(r.ok.my_value.name, "gizmo");
}

TEST(Widget, make_widget_err) {
    WidgetResult r = make_widget(-1, "bad");
    REQUIRE_EQ(r.tag, DBJ_RESULT_ERR);
    CHECK_STREQ(r.err.message, "negative id");
}

TEST(Midget, make_midget_ok) {
    MidgetResult r = make_midget(1, "gizmo-jr");
    REQUIRE_EQ(r.tag, DBJ_RESULT_OK);
    CHECK_EQ(r.ok.my_value.id, 1);
    CHECK_STREQ(r.ok.my_value.name, "gizmo-jr");
}

TEST(Midget, make_midget_err) {
    MidgetResult r = make_midget(-1, "bad-jr");
    REQUIRE_EQ(r.tag, DBJ_RESULT_ERR);
    CHECK_STREQ(r.err.message, "negative id");
}
// -----------------------------------------------------------------------------
static void show_widget_result(WidgetResult r) {
    switch (r.tag) {
        case DBJ_RESULT_OK:
            DBJ_LOG("ok: id=%d name=%s", r.ok.my_value.id, r.ok.my_value.name);
            break;
        case DBJ_RESULT_ERR:
            DBJ_LOG("err: location=%s message=%s", r.err.location, r.err.message);
            break;
        case DBJ_RESULT_WARN:
            DBJ_WARN_LOG("warn: location=%s message=%s", r.err.location, r.err.message);
            break;
        case DBJ_RESULT_FATAL:
            DBJ_FATAL_LOG("fatal: location=%s message=%s", r.err.location, r.err.message);
            break;
    }
}

static void show_midget_result(MidgetResult r) {
    switch (r.tag) {
        case DBJ_RESULT_OK:
            DBJ_LOG("ok: id=%d name=%s", r.ok.my_value.id, r.ok.my_value.name);
            break;
        case DBJ_RESULT_ERR:
            DBJ_LOG("err: location=%s message=%s", r.err.location, r.err.message);
            break;
        case DBJ_RESULT_WARN:
            DBJ_WARN_LOG("warn: location=%s message=%s", r.err.location, r.err.message);
            break;
        case DBJ_RESULT_FATAL:
            DBJ_FATAL_LOG("fatal: location=%s message=%s", r.err.location, r.err.message);
            break;
    }
}

#define SHOW_RESULT(x_) _Generic((x_),        \
    WidgetResult: show_widget_result,         \
    MidgetResult: show_midget_result)(x_)
// -----------------------------------------------------------------------------
// Demonstrates defer, DBJ_LOOP and SHOW_RESULT's _Generic dispatch together,
// as a TAU test rather than a separate pre-main function -- that way its
// output is a normal "[ RUN ]"/"[ OK ]" test-suite line like every other
// TEST() here, instead of banner-like output printed before TAU's own
// "Running N test suites" line even starts.
TEST(Demo, defer_and_loop) {
    defer {
        DBJ_LOG("Demo.defer_and_loop: leaving scope");
    }

    SHOW_RESULT(make_widget(1, "gizmo"));
    SHOW_RESULT(make_midget(1, "gizmo-jr"));

    SHOW_RESULT(make_widget(-1, "bad"));
    SHOW_RESULT(make_midget(-1, "bad-jr"));

    SHOW_RESULT(DBJ_RESULT_OK(Widget, ((Widget){.id = 2, .name = "widget-two"})));
    SHOW_RESULT(DBJ_RESULT_OK(Midget, ((Midget){.id = 2, .name = "midget-two"})));

    SHOW_RESULT(DBJ_RESULT_ERR(Midget, DBJ_ERR_USER, __func__, "bad midget"));

    DBJ_LOOP(3) {
        WidgetResult r = make_widget((int)loop_counter, "looped-widget");
        CHECK_EQ(r.tag, DBJ_RESULT_OK);
        CHECK_EQ(r.ok.my_value.id, (int)loop_counter);
        SHOW_RESULT(r);
    }
}

// -----------------------------------------------------------------------------
// Basic CRUD tests for DEFINE_DBJSTR_TYPE (dbj_str.h): a factory method per
// fixed-size byte buffer type, exercised with TAU TEST()s like everything
// else in this file rather than as a separate standalone test file.
DEFINE_DBJSTR_TYPE(str16, 16)

TEST(dbj_str, create_copies_source_bytes) {
    unsigned char src[16] = "hello";
    str16 s = str16_create(src);
    REQUIRE_TRUE(memcmp(s.data, src, 16) == 0, "create must copy all sz bytes");
}

TEST(dbj_str, read_roundtrips_data) {
    unsigned char src[16] = "roundtrip";
    str16 s = str16_create(src);

    unsigned char dest[16] = {};
    str16_read(&s, dest);
    REQUIRE_TRUE(memcmp(dest, src, 16) == 0, "read must yield back what create stored");
}

TEST(dbj_str, update_replaces_data) {
    unsigned char first[16] = "first";
    unsigned char second[16] = "second";

    str16 s = str16_create(first);
    s = str16_update(s, second);

    unsigned char dest[16] = {};
    str16_read(&s, dest);
    REQUIRE_TRUE(memcmp(dest, second, 16) == 0, "update must overwrite prior data");
    CHECK_TRUE(memcmp(dest, first, 16) != 0, "update must not leave the old data behind");
}

TEST(dbj_str, delete_zeroes_data) {
    unsigned char src[16] = "to be erased";
    str16 s = str16_create(src);
    s = str16_delete(s);

    unsigned char zero[16] = {};
    unsigned char dest[16] = {};
    str16_read(&s, dest);
    REQUIRE_TRUE(memcmp(dest, zero, 16) == 0, "delete must zero-fill the data");
}

// -----------------------------------------------------------------------------
// dbj_alloc.h: DBJ_MALLOC/DBJ_CALLOC/DBJ_REALLOC/DBJ_FREE/DBJ_STRDUP/
// DBJ_STRNDUP. Both allocators, TLSF and ARENA, must honour the same
// contract, so each test runs once per allocator on a fresh heap.
// See architecture/feasible/application/allocator_choice.md.
static size_t g_heap_bytes; // set from the ini file before any test runs

static void fresh_heap(bool use_arena) {
    dbj_alloc_shutdown();
    dbj_alloc_init(use_arena, g_heap_bytes);
}

#define FOR_EACH_ALLOCATOR(use_arena_)                           \
    for (int pass_ = 0; pass_ < 2; pass_++)                      \
        for (bool use_arena_ = pass_ == 1, once_ = (fresh_heap(use_arena_), true); once_; once_ = false)

TEST(dbj_alloc, malloc_and_free) {
    FOR_EACH_ALLOCATOR(use_arena) {
        int *value = DBJ_MALLOC(sizeof *value);
        REQUIRE_TRUE(value != nullptr, "DBJ_MALLOC must succeed for a tiny request");
        *value = 7;
        CHECK_EQ(*value, 7);
        DBJ_FREE(value);
        DBJ_FREE(nullptr);
    }
}

TEST(dbj_alloc, calloc_zeroes) {
    FOR_EACH_ALLOCATOR(use_arena) {
        int *values = DBJ_CALLOC(4, sizeof *values);
        REQUIRE_TRUE(values != nullptr, "DBJ_CALLOC must succeed for a tiny request");
        DBJ_LOOP(4) {
            CHECK_EQ(values[loop_counter], 0);
        }
        DBJ_FREE(values);
        CHECK_TRUE(DBJ_CALLOC(SIZE_MAX, 2) == nullptr, "count * size overflow must fail");
    }
}

TEST(dbj_alloc, realloc_grows_and_keeps_data) {
    FOR_EACH_ALLOCATOR(use_arena) {
        int *values = DBJ_REALLOC(nullptr, 2 * sizeof *values);
        REQUIRE_TRUE(values != nullptr, "DBJ_REALLOC of nullptr must behave like DBJ_MALLOC");
        values[0] = 1;
        values[1] = 2;

        values = DBJ_REALLOC(values, 400 * sizeof *values);
        REQUIRE_TRUE(values != nullptr, "DBJ_REALLOC must succeed growing a tiny request");
        CHECK_EQ(values[0], 1);
        CHECK_EQ(values[1], 2);

        CHECK_TRUE(DBJ_REALLOC(values, g_heap_bytes) == nullptr, "a request beyond the heap must fail");
        CHECK_EQ(values[1], 2); // a failed realloc leaves the block alone
        DBJ_FREE(values);
    }
}

TEST(dbj_alloc, strdup_and_strndup) {
    FOR_EACH_ALLOCATOR(use_arena) {
        char *whole = DBJ_STRDUP("gizmo");
        REQUIRE_TRUE(whole != nullptr, "DBJ_STRDUP must succeed for a tiny string");
        CHECK_STREQ(whole, "gizmo");
        DBJ_FREE(whole);

        char *part = DBJ_STRNDUP("gizmo-jr", 5);
        REQUIRE_TRUE(part != nullptr, "DBJ_STRNDUP must succeed for a tiny string");
        CHECK_STREQ(part, "gizmo");
        DBJ_FREE(part);
    }
}

// The one difference between the two: fill the heap with fixed-size
// blocks, free them all, then ask for one more. TLSF has the space
// back, ARENA does not. Also reports how many blocks fit.
TEST(dbj_alloc, exhaustion_then_free) {
    FOR_EACH_ALLOCATOR(use_arena) {
        constexpr size_t probeBytes = 256;
        size_t successes = 0;
        void *chain = nullptr;

        DBJ_LOOP(1000000) {
            void *block = DBJ_MALLOC(probeBytes);
            if (!block)
                break;
            *(void **)block = chain;
            chain = block;
            successes++;
        }

        DBJ_LOG("%s exhaustion findings: %zu x %zu-byte blocks fit (%zu bytes payload, "
                        "%zu bytes peak used) into a %zu-byte heap",
                        dbj_alloc_name(), successes, probeBytes, successes * probeBytes,
                        dbj_alloc_peak_used_bytes(), dbj_alloc_capacity_bytes());
        CHECK_TRUE(successes > 0, "at least one 256-byte allocation must fit the configured heap");

        size_t full_bytes = dbj_alloc_used_bytes();
        while (chain) {
            void *next = *(void **)chain;
            DBJ_FREE(chain);
            chain = next;
        }

        void *again = DBJ_MALLOC(probeBytes);
        if (use_arena) {
            CHECK_TRUE(again == nullptr, "ARENA must not reuse freed memory");
            CHECK_EQ(dbj_alloc_used_bytes(), full_bytes);
        } else {
            CHECK_TRUE(again != nullptr, "TLSF must reuse freed memory");
            DBJ_FREE(again);
            CHECK_EQ(dbj_alloc_used_bytes(), (size_t)0);
        }
    }
}

// Several threads on one heap, as in the browser, where pages load on
// their own threads. Each worker fills its block with its own byte
// value: a wrong byte later means two threads were given the same memory.
#define WORKER_COUNT 4

typedef struct {
    pthread_t     thread;
    unsigned char fill;
    int           rounds;
    size_t        bad_bytes;
    size_t        served;
} Worker;

static size_t count_wrong_bytes(const unsigned char *block, size_t size, unsigned char fill) {
    size_t wrong = 0;
    for (size_t i = 0; i < size; i++)
        wrong += block[i] != fill;
    return wrong;
}

static void *worker_run(void *arg) {
    Worker *worker = arg;
    for (int i = 0; i < worker->rounds; i++) {
        size_t size = 16 + (size_t)(i % 40) * 8;
        unsigned char *block = DBJ_MALLOC(size);
        if (!block)
            continue;
        memset(block, worker->fill, size);

        unsigned char *grown = DBJ_REALLOC(block, size * 2);
        if (grown)
            block = grown;
        worker->bad_bytes += count_wrong_bytes(block, size, worker->fill);
        worker->served++;
        DBJ_FREE(block);
    }
    return nullptr;
}

TEST(dbj_alloc, threads_share_one_heap) {
    FOR_EACH_ALLOCATOR(use_arena) {
        // ARENA never gets memory back, so it can only serve a few rounds.
        int rounds = use_arena ? 400 : 50000;
        Worker workers[WORKER_COUNT] = {};
        int started = 0;
        for (int i = 0; i < WORKER_COUNT; i++) {
            workers[i].fill = (unsigned char)(i + 1);
            workers[i].rounds = rounds;
            if (pthread_create(&workers[i].thread, nullptr, worker_run, &workers[i]) != 0)
                break;
            started++;
        }
        for (int i = 0; i < started; i++)
            pthread_join(workers[i].thread, nullptr);

        REQUIRE_EQ(started, WORKER_COUNT);
        for (int i = 0; i < WORKER_COUNT; i++) {
            CHECK_EQ(workers[i].bad_bytes, (size_t)0);
            CHECK_TRUE(workers[i].served > 0, "every thread must get memory");
        }
        if (!use_arena) {
            CHECK_EQ(dbj_alloc_used_bytes(), (size_t)0);
            CHECK_EQ(tlsf_check(g_dbj_alloc_tlsf), 0);
        }
    }
}

// Installed physical RAM, in bytes -- reported alongside the OOM
// probe's findings for context. A fallback of 4 GiB stands in only if
// the OS cannot report it.
static size_t physical_ram_bytes(void) {
#if defined(_WIN32)
    MEMORYSTATUSEX status = {.dwLength = sizeof status};
    if (GlobalMemoryStatusEx(&status))
        return (size_t)status.ullTotalPhys;
#else
    long pages = sysconf(_SC_PHYS_PAGES);
    long page_size = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && page_size > 0)
        return (size_t)pages * (size_t)page_size;
#endif
    return 4ULL * 1024 * 1024 * 1024;
}

// What is actually free right now -- RAM plus swap, read fresh at
// probe time rather than installed-at-boot totals -- the real
// headroom the OOM probe below must not exceed on a machine it might
// itself be running on. A fallback of 512 MiB stands in only if the OS
// cannot report it.
static size_t available_budget_bytes(void) {
#if defined(_WIN32)
    MEMORYSTATUSEX status = {.dwLength = sizeof status};
    if (GlobalMemoryStatusEx(&status))
        return (size_t)status.ullAvailPhys + (size_t)status.ullAvailPageFile;
#else
    FILE *meminfo = fopen("/proc/meminfo", "r");
    if (meminfo) {
        unsigned long long available_kb = 0, swap_free_kb = 0;
        char line[256];
        while (fgets(line, sizeof line, meminfo)) {
            unsigned long long value = 0;
            if (sscanf(line, "MemAvailable: %llu kB", &value) == 1)
                available_kb = value;
            else if (sscanf(line, "SwapFree: %llu kB", &value) == 1)
                swap_free_kb = value;
        }
        fclose(meminfo);
        if (available_kb || swap_free_kb)
            return (size_t)(available_kb + swap_free_kb) * 1024;
    }
#endif
    return 512ULL * 1024 * 1024;
}

// How fast do we reach OOM on this machine: grows real OS allocations
// (plain malloc, not DBJ_MALLOC -- this characterizes the hardware/OS,
// not our own heap's configured ceiling, which exhaustion_then_free
// above already covers) in 64 MB chunks, touching
// every page of each one so Linux's lazy overcommit cannot hand out
// virtual address space for free -- only a chunk the kernel has
// actually backed with physical memory (or swap) counts. Stops at the
// first real allocation failure, or at 80% of currently-free RAM+swap,
// whichever comes first: this is a machine this probe may itself be
// running on, so the cap stays below "everything free", not above
// installed RAM, to avoid dragging it (and whatever else is running)
// through real thrashing or the OOM killer.
TEST(dbj_alloc, oom_probe_how_fast_to_exhaustion) {
    constexpr size_t chunkBytes = 64ULL * 1024 * 1024;
    constexpr size_t pageStride = 4096;

    size_t cap_bytes = available_budget_bytes() / 10 * 8;

    struct timespec start = {}, end = {};
    clock_gettime(CLOCK_MONOTONIC, &start);

    // Chunks are kept, not freed, until the loop ends -- this is a
    // sustained-pressure probe, not a steady-state one. Freeing each
    // chunk immediately would let the allocator keep reusing the same
    // physical pages forever, and the real exhaustion point (or the
    // safety cap) would never actually be reached.
    size_t total_bytes = 0;
    size_t chunks = 0;
    bool hit_cap = false;
    void *chain = nullptr;

    for (;;) {
        if (total_bytes + chunkBytes > cap_bytes) {
            hit_cap = true;
            break;
        }

        void *chunk = malloc(chunkBytes);
        if (!chunk)
            break;

        for (size_t offset = 0; offset < chunkBytes; offset += pageStride)
            ((volatile unsigned char *)chunk)[offset] = 1;

        *(void **)chunk = chain;
        chain = chunk;
        total_bytes += chunkBytes;
        chunks++;
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    double elapsed = (double)(end.tv_sec - start.tv_sec) +
                      (double)(end.tv_nsec - start.tv_nsec) / 1e9;

    DBJ_LOG("OOM probe: %zu x 64MB chunks (%zu bytes) committed in %.3fs before %s, "
                    "installed RAM %zu bytes, available budget cap %zu bytes",
                    chunks, total_bytes, elapsed,
                    hit_cap ? "hitting the 80%-of-free safety cap" : "a real allocation failure",
                    physical_ram_bytes(), cap_bytes);
    CHECK_TRUE(chunks > 0, "at least one 64MB chunk must be allocatable on this machine");

    while (chain) {
        void *next = *(void **)chain;
        free(chain);
        chain = next;
    }
}

// -----------------------------------------------------------------------------
// corelib_smoke_test.ini must live in the same folder as the built binary
// (the Makefile copies it there) -- looking for it relative to the
// caller's current working directory, as an earlier version of this file
// did, breaks the moment the binary is run from anywhere else. Looking
// next to the running executable's own path instead works regardless of
// the caller's cwd.
#define INI_FILENAME          "corelib_smoke_test.ini"
#define INI_SEMVER_KEY        "corelib_smoke_test_semver"
#define INI_SEMVER_SENTINEL   "UNKNOWN" // obviously-wrong: never a real version
#define INI_ARENA_MB_KEY      "arena_megabytes"
#define INI_ARENA_MB_DEFAULT  1
#define SEMVER_BUFFER_SIZE    32
#define PATH_BUFFER_SIZE      4096

// Directory the running binary lives in, no trailing separator; empty
// string if it can't be determined (caller then falls back to cwd).
static void executable_dir(char out[static PATH_BUFFER_SIZE]) {
#if defined(_WIN32)
    DWORD length = GetModuleFileNameA(NULL, out, PATH_BUFFER_SIZE);
    out[length < PATH_BUFFER_SIZE ? length : PATH_BUFFER_SIZE - 1] = '\0';
#else
    ssize_t length = readlink("/proc/self/exe", out, PATH_BUFFER_SIZE - 1);
    out[length > 0 ? length : 0] = '\0';
#endif

    char *last_separator = strrchr(out, '/');
#if defined(_WIN32)
    char *last_backslash = strrchr(out, '\\');
    if (last_backslash > last_separator)
        last_separator = last_backslash;
#endif
    if (last_separator)
        *last_separator = '\0';
    else
        out[0] = '\0';
}

typedef struct {
    char  *semver;
    bool   semver_found;
    int    arena_megabytes;
    bool   arena_megabytes_found;
} IniParse;

// ini_parse's callback contract (see its line-loop in inifile.h): return
// nonzero to say this name/value line was handled successfully, or 0 to
// mark this line a parse error (its number then surfaces as
// Inifile_result.optional_line_no_). Either way ini_parse keeps reading to
// the end of the file -- the return value does not stop it. This handler
// is a filter, not a validator: a line whose name it does not recognize is
// still a successfully-parsed line, just one with nothing for this handler
// to do, so it returns 1 unconditionally rather than only when it matches.
static int ini_handler(void *user, const char section[static MAX_SECTION],
                        const char name[static MAX_NAME],
                        const char value[static DBJ_INIFILE_MAX_LINE]) {
    (void)section;
    IniParse *parse = (IniParse *)user;

    if (strcmp(name, INI_SEMVER_KEY) == 0) {
        size_t len = strlen(value);
        if (len >= 2 && value[0] == '"' && value[len - 1] == '"')
            snprintf(parse->semver, SEMVER_BUFFER_SIZE, "%.*s", (int)(len - 2), value + 1);
        else
            snprintf(parse->semver, SEMVER_BUFFER_SIZE, "%s", value);
        parse->semver_found = true;
    } else if (strcmp(name, INI_ARENA_MB_KEY) == 0) {
        parse->arena_megabytes = atoi(value);
        parse->arena_megabytes_found = parse->arena_megabytes > 0;
    }
    return 1;
}

// semver is set to INI_SEMVER_SENTINEL and arena_megabytes to
// INI_ARENA_MB_DEFAULT up front, and either stays that way if the ini
// file is missing, unreadable, or simply does not contain that key -- a
// plausible-looking semver fallback would silently pass for a genuine one
// in the banner, so that default is deliberately not a valid semver.
static void read_ini(char semver_out[static SEMVER_BUFFER_SIZE], int *arena_megabytes_out) {
    snprintf(semver_out, SEMVER_BUFFER_SIZE, "%s", INI_SEMVER_SENTINEL);
    *arena_megabytes_out = INI_ARENA_MB_DEFAULT;

    char exe_dir[PATH_BUFFER_SIZE] = {};
    executable_dir(exe_dir);

    char ini_path[PATH_BUFFER_SIZE + sizeof INI_FILENAME + 1] = {};
    snprintf(ini_path, sizeof ini_path, "%s%s%s",
             exe_dir, exe_dir[0] ? "/" : "", INI_FILENAME);

    IniParse parse = {.semver = semver_out, .arena_megabytes = INI_ARENA_MB_DEFAULT};
    Inifile_result result = ini_parse(ini_path, ini_handler, &parse);

    if (result.error_)
        DBJ_ERR_LOG("could not open %s (errno %d), using default version %s", ini_path, result.error_, semver_out);
    else if (result.optional_line_no_)
        DBJ_ERR_LOG("parse error at line %d in %s, using default version %s", result.optional_line_no_, ini_path, semver_out);
    else if (!parse.semver_found)
        DBJ_ERR_LOG("key %s not found in %s, using default version %s", INI_SEMVER_KEY, ini_path, semver_out);

    if (parse.arena_megabytes_found)
        *arena_megabytes_out = parse.arena_megabytes;
    else
        DBJ_ERR_LOG("key %s not found in %s, using default %d MB", INI_ARENA_MB_KEY, ini_path, INI_ARENA_MB_DEFAULT);
}

//////////////////////////////////////////////////////////////////////////////////////////////////////////
__attribute__((constructor))
static void smoke_test_banner(void) {
    char semver[SEMVER_BUFFER_SIZE] = {};
    int  arena_megabytes = INI_ARENA_MB_DEFAULT;
    read_ini(semver, &arena_megabytes);

    g_heap_bytes = (size_t)arena_megabytes * 1024 * 1024;
    DBJ_LOG("dbj_alloc heap size: %d MB", arena_megabytes);

    dbj_clintro("corelib_smoke_test", semver);
}
/////////////////////////////////////////////////////////////////////////////////////////////////////////