#include "browser/pictures.h"
#include "css/parser.h"
#include "html/dom_node.h"
#include "browser/tabs.h"
#include "network/network.h"
#include "utils/dbj_browser_log.h"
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
} Picture;

/* The picture thread fills in one surface after the other, and then counts it in arrived.
   The main thread only looks at those already counted, so there is nothing to lock. */
struct picture_load
{
    SDL_Thread *thread;
    atomic_bool cancelled;
    atomic_int arrived;
    int placed; /* how many of those the page has already */
    int count;
    struct picture_load *next;
    Picture pictures[];
};

static picture_load *cancelledPictures;

static SDL_Surface *fetchPicture(const char *url, const atomic_bool *cancelled)
{
    BinaryFetch fetched = fetchUrlSyncBinary(url, cancelled);
    if (!fetched.data)
        return nullptr;
    defer { DBJ_FREE(fetched.data); }

    SDL_RWops *stream = SDL_RWFromConstMem(fetched.data, (int)fetched.size);
    return stream ? IMG_Load_RW(stream, 1) : nullptr;
}

static int loadPictures(void *arg)
{
    picture_load *load = arg;
    defer { networkThreadEnd(); }

    /* When cancelled the rest is still counted, which tells that the thread is done. */
    for (int i = 0; i < load->count; i++)
    {
        load->pictures[i].surface = fetchPicture(load->pictures[i].url, &load->cancelled);
        atomic_store(&load->arrived, i + 1);
    }
    return 0;
}

static void freePictures(picture_load *load)
{
    SDL_WaitThread(load->thread, nullptr);
    for (int i = 0; i < load->count; i++)
    {
        DBJ_FREE(load->pictures[i].url);
        if (i >= load->placed)
            SDL_FreeSurface(load->pictures[i].surface);
    }
    DBJ_FREE(load);
}

static char *pictureUrl(const tab_t *tab, const dom_attr *src)
{
    size_t len = slice_len(src->value);
    char *text = DBJ_MALLOC(len + 1);
    if (!text)
        return nullptr;
    defer { DBJ_FREE(text); }
    memcpy(text, slice_ptr(src->value), len);
    text[len] = '\0';

    ResolvedUrlPtrResult resolved = resolveURL(tab->src, text);
    if (DBJ_RESULT_IS_FATAL(resolved))
    {
        DBJ_FATAL_LOG("Out of memory: pictureUrl: resolveURL failed: %s", resolved.err.message);
        exit(1);
    }
    if (DBJ_RESULT_IS_OK(resolved))
        return resolved.ok.my_value;
    DBJ_WARN_LOG("pictureUrl: resolveURL failed: %s", resolved.err.message);
    return nullptr;
}

/* The src of tag when it is an img that has one. */
static const dom_attr *pictureSrc(const dom_node *tag)
{
    return tag->kind == DOM_ELEMENT && tag->element.html.enum_ == HTML_ELEMENT_IMG
               ? dom_attr_find(tag->element.attrs, "src") : nullptr;
}

void start_pictures(tab_t *tab)
{
    if (!dbj_config.render_images)
        return;

    int count = 0, depth = 0;
    for (const dom_node *tag = tab->DOM; tag; tag = dom_next(tag, tab->DOM, &depth))
        count += pictureSrc(tag) != nullptr;
    if (!count)
        return;

    picture_load *load = DBJ_CALLOC(1, sizeof(*load) + (size_t)count * sizeof(load->pictures[0]));
    if (!load)
        return;
    atomic_init(&load->cancelled, false);
    atomic_init(&load->arrived, 0);
    depth = 0;
    for (dom_node *tag = tab->DOM; tag; tag = (dom_node *)dom_next(tag, tab->DOM, &depth))
        if (pictureSrc(tag))
            load->pictures[load->count++] = (Picture){.url = pictureUrl(tab, pictureSrc(tag)), .tag = tag};

    load->thread = SDL_CreateThread(loadPictures, "pictures", load);
    if (!load->thread)
    {
        DBJ_ERR_LOG("start_pictures: no thread: %s", SDL_GetError());
        freePictures(load);
        return;
    }
    tab->pictures = load;
}

void update_pictures(tab_t *tab)
{
    picture_load *load = tab->pictures;
    if (!load)
        return;

    int arrived = atomic_load(&load->arrived);
    if (load->placed < arrived)
    {
        for (; load->placed < arrived; load->placed++)
        {
            const Picture *picture = &load->pictures[load->placed];
            html_element *html = &picture->tag->element.html;
            html->img.surface = picture->surface;
            html->img.pixelWidth = picture->surface ? picture->surface->w : picture_failed;
            html->img.pixelHeight = picture->surface ? picture->surface->h : picture_failed;
            if (!picture->surface)
                parse_style(picture->tag, &tab->fontCache); /* it gets a frame */
        }
        layout_page(tab);
    }

    if (load->placed == load->count)
    {
        tab->pictures = nullptr;
        freePictures(load);
    }
}

void cancel_pictures(tab_t *tab)
{
    picture_load *load = tab->pictures;
    if (!load)
        return;

    tab->pictures = nullptr;
    atomic_store(&load->cancelled, true);
    load->next = cancelledPictures;
    cancelledPictures = load;
}

void collect_cancelled_pictures(bool wait)
{
    for (picture_load **next = &cancelledPictures; *next;)
    {
        picture_load *load = *next;
        if (wait || atomic_load(&load->arrived) == load->count)
        {
            *next = load->next;
            freePictures(load);
        }
        else
            next = &load->next;
    }
}
