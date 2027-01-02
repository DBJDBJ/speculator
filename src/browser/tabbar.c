#include "browser/tabbar.h"
#include "renderer/renderer.h"
#include "renderer/page_view_tool.h"
#include <dbj_log.h>

#include <dbj_alloc.h>

#include <pthread.h>

[[nodiscard]] tab_t *tab_bar_first(tab_bar_t *self)
{
    for (int index = 0; index < self->tabs.count; index++)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] tab_t *tab_bar_last(tab_bar_t *self)
{
    for (int index = self->tabs.count - 1; index >= 0; index--)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] tab_t *tab_bar_next(tab_bar_t *self, const tab_t *tab)
{
    for (int index = (int)(tab - self->tabs.items) + 1; index < self->tabs.count; index++)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] tab_t *tab_bar_prev(tab_bar_t *self, const tab_t *tab)
{
    for (int index = (int)(tab - self->tabs.items) - 1; index >= 0; index--)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] tab_t *tab_bar_current(tab_bar_t *self)
{
    return self->current >= 0 ? &self->tabs.items[self->current] : nullptr;
}

void tab_bar_set_current(tab_bar_t *self, tab_t *tab)
{
    if (self->current != (tab ? (int)(tab - self->tabs.items) : -1))
        page_view_reset(); /* a different tab's page now on screen, not the one it was showing */
    self->current = tab ? (int)(tab - self->tabs.items) : -1;
}

[[nodiscard]] tab_ptr_result_t tab_bar_add(tab_bar_t *self, const char title[static 2], const char logo_src[static 1])
{
    tab_t *tab = tab_array_get_next_free(&self->tabs);
    if (!tab)
    {
        /* debug builds: DBJ_FATAL_LOG exits -- max_tabs (512) sits above
           load_local_tests's worst case, so reaching it during a debug/
           stress run is a bug, not a thing to size around. Release builds
           (max_tabs 128): DBJ_FATAL_LOG only logs, so a real end user who
           opens one tab too many just loses that tab, loudly, in
           speculator.log, not the whole browser -- the ERR result below
           is how the caller finds out. */
        DBJ_FATAL_LOG("%s: no free tab slot (max_tabs reached)", __func__);
        return DBJ_RESULT_ERR(TabPtr, TAB_BAR_ERR_NO_FREE_SLOT, __func__, "no free tab slot");
    }

    if (!fill_new_tab(tab, title, logo_src))
    {
        tab_array_remove(&self->tabs, (int)(tab - self->tabs.items));
        return DBJ_RESULT_ERR(TabPtr, TAB_BAR_ERR_FILL_FAILED, __func__, "fill_new_tab failed");
    }

    tab_bar_set_current(self, tab);

    DBJ_LOG("tab_bar_add: new tab ready, title='%s'", title);
    return DBJ_RESULT_OK(TabPtr, tab);
}

void tab_bar_close(tab_bar_t *self, tab_t *tab)
{
    if (tab == nullptr)
        return;

    if (hovered_close_tab == tab)
        hovered_close_tab = nullptr;

    bool wasCurrent = tab_bar_current(self) == tab;

    tab_array_remove(&self->tabs, (int)(tab - self->tabs.items));

    if (wasCurrent)
    {
        tab_t *fallback = tab_bar_next(self, tab);
        if (!fallback)
            fallback = tab_bar_prev(self, tab);
        tab_bar_set_current(self, fallback);
    }
}

[[nodiscard]] int tab_bar_max_offset(tab_bar_t *self)
{
    int tabsWidth = 0;
    for (tab_t *tab = tab_bar_first(self); tab; tab = tab_bar_next(self, tab))
        tabsWidth += tab_width(tab) + 2 * BORDER_PADDING;

    int visibleWidth = (WINDOW_W - BORDER_PADDING * 8 - 3 * BORDER_ICON_H) - MENU_BUTTON_WIDTH;

    int max = tabsWidth - visibleWidth;
    return max > 0 ? max : 0;
}

void tab_bar_release(tab_bar_t *self)
{
    while (tab_bar_first(self))
        tab_bar_close(self, tab_bar_first(self));

    DBJ_FREE(self->tabs.items);
    self->tabs.items = nullptr;
    self->tabs.count = 0;
    self->tabs.capacity = 0;
}

tab_bar_t *tab_bar_instance(void)
{
#if DBJ_DEBUG_BUILD
    /* First caller sets the rule; every later call is checked against it.
       Safe in practice because, today, the only caller before any
       background thread exists is main() itself setting up the first
       frame -- if that stops being true, this is exactly the kind of
       thing meant to catch it. */
    static pthread_t mainThread;
    static bool mainThreadSet = false;
    if (!mainThreadSet)
    {
        mainThread = pthread_self();
        mainThreadSet = true;
    }
    else if (!pthread_equal(pthread_self(), mainThread))
        DBJ_FATAL_LOG("%s: wrong thread", __func__);
#endif

    static tab_bar_t instance = { .current = -1 };
    return &instance;
}
