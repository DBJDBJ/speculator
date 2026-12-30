#include "browser/page.h"
#include "html/parser.h"
#include "html/layout.h"
#include "renderer/renderer.h"

#include <dbj_alloc.h>

void page_init(page_t *page)
{
    page->destroy_contents = free_page_contents;
    page->create_dom = create_dom;
    page->fit = fit_page;
    page->restyle = restyle_page;
    page->serialize = serialize_parsed_html;
    page->build_layout = build_layout;
    page->layout = layout_page;
    page->toggle_details = toggle_details;
    page->render = render_layout;
    page->render_background = render_page_background;
    page->scrollbar_rect = vertical_scrollbar_rect;
    page->draw_scrollbar = draw_vertical_scrollbar;
}

page_t *page_create(void)
{
    page_t *page = DBJ_CALLOC(1, sizeof(*page));
    if (!page)
        return nullptr;
    page_init(page);
    return page;
}
