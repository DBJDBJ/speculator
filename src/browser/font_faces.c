#include "browser/font_faces.h"
#include "css/font_face.h"
#include "html/dom_node.h"
#include "html/parser.h"
#include "browser/app_t.h"
#include "browser/wake.h"
#include "network/network.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include <dbj_alloc.h>
#include <dbj_defer.h>

#include <SDL2/SDL.h>

#include <ctype.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* One @font-face rule's fetch: the file, once it has one, to hand to its css_font_face. */
typedef struct
{
    css_font_face *face;
    char *url;            /* nullptr when its src list had nothing fetchable */
    unsigned char *bytes; /* nullptr when there was no url, or the fetch failed */
    size_t size;
} font_face_fetch;

/* The fetch thread fills in one fetch after the other, and then counts it in arrived.
   The main thread only looks at those already counted, so there is nothing to lock --
   same shape as browser/pictures.c's picture_load. */
struct font_face_load
{
    SDL_Thread *thread;
    atomic_bool cancelled;
    atomic_int arrived;
    int placed; /* how many of those the page has already */
    cache_reason_t reason;
    int count;
    struct font_face_load *next;
    font_face_fetch fetches[];
};

static font_face_load *cancelled_font_faces;

/* cur is just after a '(': returns its matching ')', or end if it never closes. */
[[nodiscard]] static const char *close_paren(const char *cur, const char *end)
{
    for (; cur < end; cur++)
    {
        if (*cur == '"' || *cur == '\'')
        {
            char quote = *cur;
            for (cur++; cur < end && *cur != quote; cur++)
                if (*cur == '\\')
                    cur++;
        }
        else if (*cur == ')')
            return cur;
    }
    return end;
}

/* The first comma of src's own list that is outside quotes and parens; end if there is
   none, meaning cur to end is the list's last (or only) entry. */
[[nodiscard]] static const char *next_entry(const char *cur, const char *end)
{
    for (; cur < end; cur++)
    {
        if (*cur == '"' || *cur == '\'')
        {
            char quote = *cur;
            for (cur++; cur < end && *cur != quote; cur++)
                if (*cur == '\\')
                    cur++;
        }
        else if (*cur == '(')
            cur = close_paren(cur + 1, end);
        else if (*cur == ',')
            return cur;
    }
    return end;
}

[[nodiscard]] static bool starts_word(const char *cur, const char *end, const char *word)
{
    size_t len = strlen(word);
    return (size_t)(end - cur) >= len && strncasecmp(cur, word, len) == 0;
}

/* The argument between a url()/local()'s parens, quotes and surrounding space stripped. */
[[nodiscard]] static dbj_str_slice function_arg(const char *cur, const char *end)
{
    while (cur < end && isspace((unsigned char)*cur))
        cur++;
    while (end > cur && isspace((unsigned char)end[-1]))
        end--;
    if (end - cur >= 2 && (*cur == '"' || *cur == '\'') && end[-1] == *cur)
    {
        cur++;
        end--;
    }
    return slice_make((size_t)(end - cur), cur);
}

/* The first fetchable url() in srcList (a @font-face src value's own comma list), as a
   fresh string; nullptr if the list has none -- only a local() entry, say, which names a
   font already installed rather than something to fetch. No filtering by format() hint or
   file extension: fonts_solution.md's step 6 found this machine's FreeType reads WOFF2
   directly, so the simplest thing is to just try opening whatever the first url() gives. */
[[nodiscard]] static char *first_loadable_url(dbj_str_slice srcList)
{
    const char *cur = slice_ptr(srcList);
    const char *end = cur + slice_len(srcList);
    while (cur < end)
    {
        const char *comma = next_entry(cur, end);
        const char *entry = cur;
        while (entry < comma && isspace((unsigned char)*entry))
            entry++;
        if (starts_word(entry, comma, "url("))
        {
            dbj_str_slice arg = function_arg(entry + 4, close_paren(entry + 4, comma));
            if (!slice_len(arg))
                return nullptr;
            char *url = DBJ_MALLOC(slice_len(arg) + 1);
            if (url)
            {
                memcpy(url, slice_ptr(arg), slice_len(arg));
                url[slice_len(arg)] = '\0';
            }
            return url;
        }
        cur = comma < end ? comma + 1 : end;
    }
    return nullptr;
}

[[nodiscard]] static char *font_face_url(const tab_t *tab, const char *raw)
{
    ResolvedUrlPtrResult resolved = resolve_url(tab->src, raw);
    if (DBJ_RESULT_IS_FATAL(resolved))
    {
        DBJ_FATAL_LOG("Out of memory: font_face_url: resolve_url failed: %s", resolved.err.message);
        exit(1);
    }
    if (DBJ_RESULT_IS_OK(resolved))
        return resolved.ok.my_value;
    DBJ_WARN_LOG("font_face_url: resolve_url failed: %s", resolved.err.message);
    return nullptr;
}

static int load_font_faces(void *arg)
{
    font_face_load *load = arg;
    defer { network_thread_end(); }

    /* When cancelled the rest is still counted, which tells that the thread is done. */
    for (int index = 0; index < load->count; index++)
    {
        font_face_fetch *fetch = &load->fetches[index];
        if (fetch->url)
        {
            binary_fetch fetched = fetch_url_sync_binary(fetch->url, load->reason, &load->cancelled);
            fetch->bytes = (unsigned char *)fetched.data;
            fetch->size = fetched.size;
        }
        atomic_store(&load->arrived, index + 1);
        wake_post(); /* the main loop may be asleep in SDL_WaitEvent -- wake it to notice */
    }
    return 0;
}

static void free_font_faces(font_face_load *load)
{
    SDL_WaitThread(load->thread, nullptr);
    for (int index = 0; index < load->count; index++)
    {
        DBJ_FREE(load->fetches[index].url);
        if (index >= load->placed) /* otherwise its face owns these bytes now */
            DBJ_FREE(load->fetches[index].bytes);
    }
    DBJ_FREE(load);
}

void start_font_faces(tab_t *tab)
{
    const page_t *page = page_of(tab);
    if (!dbj_config.render_fonts || !page->fontFaces)
        return;

    int count = 0;
    for (const css_font_face *face = page->fontFaces; face; face = face->next)
        count++;

    font_face_load *load = DBJ_CALLOC(1, sizeof(*load) + (size_t)count * sizeof(load->fetches[0]));
    if (!load)
        return;
    load->reason = tab->reason;
    atomic_init(&load->cancelled, false);
    atomic_init(&load->arrived, 0);
    for (css_font_face *face = page->fontFaces; face; face = face->next)
    {
        char *rawUrl = first_loadable_url(face->srcList);
        char *url = rawUrl ? font_face_url(tab, rawUrl) : nullptr;
        DBJ_FREE(rawUrl);
        load->fetches[load->count++] = (font_face_fetch){.face = face, .url = url};
    }

    load->thread = SDL_CreateThread(load_font_faces, "font faces", load);
    if (!load->thread)
    {
        DBJ_ERR_LOG("start_font_faces: no thread: %s", SDL_GetError());
        free_font_faces(load);
        return;
    }
    tab->fontFaceLoad = load;
}

void update_font_faces(tab_t *tab)
{
    font_face_load *load = tab->fontFaceLoad;
    if (!load)
        return;

    int arrived = atomic_load(&load->arrived);
    if (load->placed < arrived)
    {
        bool anyLoaded = false;
        for (; load->placed < arrived; load->placed++)
        {
            font_face_fetch *fetch = &load->fetches[load->placed];
            fetch->face->bytes = fetch->bytes;
            fetch->face->size = fetch->bytes ? fetch->size : 0;
            anyLoaded = anyLoaded || fetch->bytes != nullptr;
        }
        /* A fetched font can change which family every matching element uses, not just one
           box's size, so this needs the same full restyle page->fit() does for @media. */
        if (anyLoaded)
        {
            page_t *page = page_of(tab);
            page->restyle(page);
        }
    }

    if (load->placed == load->count)
    {
        tab->fontFaceLoad = nullptr;
        free_font_faces(load);
    }
}

void cancel_font_faces(tab_t *tab)
{
    font_face_load *load = tab->fontFaceLoad;
    if (!load)
        return;

    tab->fontFaceLoad = nullptr;
    atomic_store(&load->cancelled, true);
    load->next = cancelled_font_faces;
    cancelled_font_faces = load;
}

void collect_cancelled_font_faces(bool wait)
{
    for (font_face_load **next = &cancelled_font_faces; *next;)
    {
        font_face_load *load = *next;
        if (wait || atomic_load(&load->arrived) == load->count)
        {
            *next = load->next;
            free_font_faces(load);
        }
        else
            next = &load->next;
    }
}
