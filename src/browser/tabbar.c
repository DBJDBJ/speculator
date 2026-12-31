#include "browser/tabbar.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"

#include <dbj_alloc.h>

#include <pthread.h>

/* ---- private -- never call these except through
   tab_bar_instance()->op(...), the only functions assigned onto
   tab_bar_t's own fields. ---- */

[[nodiscard]] static tab_t *tab_bar_first_tab(void)
{
    tab_bar_t *self = tab_bar_instance();
    for (int index = 0; index < self->tabs.count; index++)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *tab_bar_last_tab(void)
{
    tab_bar_t *self = tab_bar_instance();
    for (int index = self->tabs.count - 1; index >= 0; index--)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *tab_bar_next_tab(const tab_t *tab)
{
    tab_bar_t *self = tab_bar_instance();
    for (int index = (int)(tab - self->tabs.items) + 1; index < self->tabs.count; index++)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *tab_bar_prev_tab(const tab_t *tab)
{
    tab_bar_t *self = tab_bar_instance();
    for (int index = (int)(tab - self->tabs.items) - 1; index >= 0; index--)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *tab_bar_current_tab(void)
{
    tab_bar_t *self = tab_bar_instance();
    return self->current >= 0 ? &self->tabs.items[self->current] : nullptr;
}

static void tab_bar_set_current_tab(tab_t *tab)
{
    tab_bar_t *self = tab_bar_instance();
    self->current = tab ? (int)(tab - self->tabs.items) : -1;
}

static void tab_bar_add_tab(const char *title, const char *logoSrc)
{
    tab_bar_t *self = tab_bar_instance();
    tab_t *tab = tab_array_get_next_free(&self->tabs);
    if (!tab)
    {
        /* debug builds: DBJ_FATAL_LOG exits -- max_tabs (512) sits above
           load_local_tests's worst case, so reaching it during a debug/
           stress run is a bug, not a thing to size around. Release builds
           (max_tabs 128): DBJ_FATAL_LOG only logs, so a real end user who
           opens one tab too many just loses that tab, loudly, in
           speculator.log, not the whole browser. */
        DBJ_FATAL_LOG("add_tab: no free tab slot (max_tabs reached)");
        return;
    }

    if (!fill_new_tab(tab, title, logoSrc))
    {
        tab_array_remove(&self->tabs, (int)(tab - self->tabs.items));
        return;
    }

    tab_bar_set_current_tab(tab);

    DBJ_LOG("add_tab: new tab ready, title='%s'", title);
}

static void tab_bar_close_tab(tab_t *tab)
{
    if (tab == nullptr)
        return;

    if (hovered_close_tab == tab)
        hovered_close_tab = nullptr;

    tab_bar_t *self = tab_bar_instance();
    bool wasCurrent = tab_bar_current_tab() == tab;

    tab_array_remove(&self->tabs, (int)(tab - self->tabs.items));

    if (wasCurrent)
    {
        tab_t *fallback = tab_bar_next_tab(tab);
        if (!fallback)
            fallback = tab_bar_prev_tab(tab);
        tab_bar_set_current_tab(fallback);
    }
}

[[nodiscard]] static int tab_bar_max_tab_offset(void)
{
    int tabsWidth = 0;
    for (tab_t *tab = tab_bar_first_tab(); tab; tab = tab_bar_next_tab(tab))
        tabsWidth += tab_width(tab) + 2 * BORDER_PADDING;

    int visibleWidth = (WINDOW_W - BORDER_PADDING * 8 - 3 * BORDER_ICON_H) - MENU_BUTTON_WIDTH;

    int max = tabsWidth - visibleWidth;
    return max > 0 ? max : 0;
}

static void tab_bar_release(void)
{
    while (tab_bar_first_tab())
        tab_bar_close_tab(tab_bar_first_tab());

    tab_bar_t *self = tab_bar_instance();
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

    static tab_bar_t instance = {
        .current = -1,
        .add_tab = tab_bar_add_tab,
        .close_tab = tab_bar_close_tab,
        .current_tab = tab_bar_current_tab,
        .set_current_tab = tab_bar_set_current_tab,
        .first_tab = tab_bar_first_tab,
        .last_tab = tab_bar_last_tab,
        .next_tab = tab_bar_next_tab,
        .prev_tab = tab_bar_prev_tab,
        .max_tab_offset = tab_bar_max_tab_offset,
        .release = tab_bar_release,
    };
    return &instance;
}
