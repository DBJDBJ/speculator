#include "browser/pictures.h"
#include "css/parser.h"
#include "html/dom_node.h"
#include "browser/app_t.h"
#include "browser/wake.h"
#include "network/network.h"
#include "renderer/renderer.h"
#include <dbj_log.h>
#include "utils/dbj_config.h"

#include <dbj_alloc.h>
#include <dbj_defer.h>

#include <SDL2/SDL_image.h>

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    char *url;            /* nullptr when the page has no usable one */
    SDL_Surface *surface; /* nullptr when it could not be loaded */
    dom_node *tag;        /* for the main thread only: the page may be gone already */
} picture_t;

/* The picture thread fills in a surface, notes which one in order, and then counts it in
   arrived. The main thread only looks at those already counted, so there is nothing to lock. */
struct picture_load
{
    SDL_Thread *thread;
    atomic_bool cancelled;
    atomic_int arrived;
    int placed; /* how many of those the page has already */
    atomic_int retried; /* bumped by fetch_urls() for each picture it is trying again */
    int reportedRetries; /* how much of retried the main thread has already told the status bar */
    int count;
    int *order; /* the pictures as they arrived: the first, the second, ... */
    const char **urls; /* those of pictures, as fetch_urls() wants them */
    cache_reason_t reason;
    struct picture_load *next;
    picture_t pictures[];
};

static picture_load *cancelled_pictures;

static void picture_arrived(void *context, int index, binary_fetch fetched)
{
    picture_load *load = context;
    if (fetched.data && !atomic_load(&load->cancelled))
    {
        SDL_RWops *stream = SDL_RWFromConstMem(fetched.data, (int)fetched.size);
        load->pictures[index].surface = stream ? IMG_Load_RW(stream, 1) : nullptr;
    }
    DBJ_FREE(fetched.data);

    int arrived = atomic_load(&load->arrived);
    load->order[arrived] = index;
    atomic_store(&load->arrived, arrived + 1);
    wake_post(); /* the main loop may be asleep in SDL_WaitEvent -- wake it to notice */
}

/* When cancelled the rest still arrives, empty, which tells that the thread is done. */
static int load_pictures(void *arg)
{
    picture_load *load = arg;
    fetch_urls(load->count, load->urls, load->reason, &load->cancelled, picture_arrived, load, &load->retried);
    return 0;
}

static void free_pictures(picture_load *load)
{
    SDL_WaitThread(load->thread, nullptr);
    for (int i = 0; i < load->count; i++)
    {
        DBJ_FREE(load->pictures[i].url);
        SDL_FreeSurface(load->pictures[i].surface); /* nullptr once the page has it */
    }
    DBJ_FREE(load->order);
    DBJ_FREE(load->urls);
    DBJ_FREE(load);
}

[[nodiscard]] static char *picture_url(const tab_t *tab, const dom_attr *src)
{
    size_t len = slice_len(src->value);
    char *text = DBJ_MALLOC(len + 1);
    if (!text)
        return nullptr;
    defer { DBJ_FREE(text); }
    memcpy(text, slice_ptr(src->value), len);
    text[len] = '\0';

    ResolvedUrlPtrResult resolved = resolve_url(tab->src, text);
    if (DBJ_RESULT_IS_FATAL(resolved))
    {
        DBJ_FATAL_LOG("Out of memory: picture_url: resolve_url failed: %s", resolved.err.message);
        exit(1);
    }
    if (DBJ_RESULT_IS_OK(resolved))
        return resolved.ok.my_value;
    DBJ_WARN_LOG("picture_url: resolve_url failed: %s", resolved.err.message);
    return nullptr;
}

/* The src of tag when it is an img that has one. */
[[nodiscard]] static const dom_attr *picture_src(const dom_node *tag)
{
    return tag->kind == DOM_ELEMENT && tag->element.html.enum_ == HTML_ELEMENT_IMG
               ? dom_attr_find(tag->element.attrs, "src") : nullptr;
}

void start_pictures(tab_t *tab)
{
    if (!dbj_config.render_images)
        return;

    const page_t *page = page_of(tab);
    int count = 0, depth = 0;
    for (const dom_node *tag = page->DOM; tag; tag = dom_next(tag, page->DOM, &depth))
        count += picture_src(tag) != nullptr;
    if (!count)
        return;

    picture_load *load = DBJ_CALLOC(1, sizeof(*load) + (size_t)count * sizeof(load->pictures[0]));
    if (!load)
        return;
    load->order = DBJ_CALLOC((size_t)count, sizeof(*load->order));
    load->urls = DBJ_CALLOC((size_t)count, sizeof(*load->urls));
    if (!load->order || !load->urls)
    {
        free_pictures(load);
        return;
    }
    load->reason = tab->reason;
    atomic_init(&load->cancelled, false);
    atomic_init(&load->arrived, 0);
    atomic_init(&load->retried, 0);
    depth = 0;
    for (dom_node *tag = page->DOM; tag; tag = (dom_node *)dom_next(tag, page->DOM, &depth))
        if (picture_src(tag))
        {
            char *url = picture_url(tab, picture_src(tag));
            load->urls[load->count] = url;
            load->pictures[load->count++] = (picture_t){.url = url, .tag = tag};
        }

    load->thread = SDL_CreateThread(load_pictures, "pictures", load);
    if (!load->thread)
    {
        DBJ_ERR_LOG("start_pictures: no thread: %s", SDL_GetError());
        free_pictures(load);
        return;
    }
    tab->pictures = load;
}

void update_pictures(tab_t *tab)
{
    picture_load *load = tab->pictures;
    if (!load)
        return;

    int retried = atomic_load(&load->retried);
    if (load->reportedRetries < retried)
    {
        load->reportedRetries = retried;
        show_status_notice("An image failed to load -- retrying", true);
    }

    int arrived = atomic_load(&load->arrived);
    if (load->placed < arrived)
    {
        page_t *page = page_of(tab);
        for (; load->placed < arrived; load->placed++)
        {
            picture_t *picture = &load->pictures[load->order[load->placed]];
            html_element *html = &picture->tag->element.html;
            html->img.surface = picture->surface;
            html->img.pixelWidth = picture->surface ? picture->surface->w : picture_failed;
            html->img.pixelHeight = picture->surface ? picture->surface->h : picture_failed;
            if (!picture->surface)
                parse_style(picture->tag, &page->fontCache); /* it gets a frame */
            picture->surface = nullptr; /* the page has it now */
        }
        page->compute_geometry(page);
    }

    if (load->placed == load->count)
    {
        tab->pictures = nullptr;
        free_pictures(load);
    }
}

void cancel_pictures(tab_t *tab)
{
    picture_load *load = tab->pictures;
    if (!load)
        return;

    tab->pictures = nullptr;
    atomic_store(&load->cancelled, true);
    load->next = cancelled_pictures;
    cancelled_pictures = load;
}

void collect_cancelled_pictures(bool wait)
{
    for (picture_load **next = &cancelled_pictures; *next;)
    {
        picture_load *load = *next;
        if (wait || atomic_load(&load->arrived) == load->count)
        {
            *next = load->next;
            free_pictures(load);
        }
        else
            next = &load->next;
    }
}
