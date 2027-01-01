#include "browser/page.h"
#include "html/parser.h"
#include "html/layout.h"
#include "renderer/renderer.h"
#include <dbj_log.h>
#include "utils/dbj_config.h"

#include <dbj_alloc.h>

void page_init(page_t *page)
{
    page->destroy_contents = free_page_contents;
    page->create_dom = create_dom;
    page->fit = fit_page;
    page->restyle = restyle_page;
    page->serialize = serialize_parsed_html;
    page->build_topology = build_topology;
    page->compute_geometry = compute_geometry;
    page->toggle_details = toggle_details;
    page->render = render_layout;
    page->render_background = render_page_background;
    page->scrollbar_rect = vertical_scrollbar_rect;
    page->draw_scrollbar = draw_vertical_scrollbar;
}

int page_array_get_next_free(page_array_t *pages)
{
    for (int index = 0; index < pages->count; index++)
        if (pages->items[index].free)
        {
            pages->items[index] = (page_t){0};
            page_init(&pages->items[index]);
            return index;
        }

    if (pages->capacity == 0)
    {
        pages->items = DBJ_CALLOC(max_tabs, sizeof(*pages->items));
        if (!pages->items)
        {
            DBJ_FATAL_LOG("Out of memory: page_array_get_next_free: failed to allocate %d page_t slots", max_tabs);
            exit(1);
        }
        pages->capacity = max_tabs;
    }

    if (pages->count >= pages->capacity)
        return -1;

    int index = pages->count++;
    page_init(&pages->items[index]);
    return index;
}

void page_array_release(page_array_t *pages, int index)
{
    page_t *page = &pages->items[index];
    if (page->free)
    {
        DBJ_WARN_LOG("page_array_release: slot %d is already free -- double release?", index);
        return;
    }
    page->destroy_contents(page);
    page->free = true;
}

page_t *page_at(page_array_t *pages, int index)
{
    if (index < 0 || index >= pages->count)
        return nullptr;
    return &pages->items[index];
}
