#include "browser/app_t.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"
#include "utils/dbj_config.h"

#include <dbj_alloc.h>

static app_t the_app;

/* ---- private, unlocked -- never call these except from the locked
   app_* wrappers below, the only functions assigned onto app_t's
   own fields: calling one of those from inside another would deadlock on
   app_t::lock. ---- */

[[nodiscard]] static tab_t *first_tab_impl(app_t *self)
{
    for (int index = 0; index < self->tabs.count; index++)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *last_tab_impl(app_t *self)
{
    for (int index = self->tabs.count - 1; index >= 0; index--)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *next_tab_impl(app_t *self, const tab_t *tab)
{
    for (int index = (int)(tab - self->tabs.items) + 1; index < self->tabs.count; index++)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *prev_tab_impl(app_t *self, const tab_t *tab)
{
    for (int index = (int)(tab - self->tabs.items) - 1; index >= 0; index--)
        if (!self->tabs.items[index].free)
            return &self->tabs.items[index];
    return nullptr;
}

[[nodiscard]] static tab_t *current_tab_impl(app_t *self)
{
    return self->current >= 0 ? &self->tabs.items[self->current] : nullptr;
}

static void set_current_tab_impl(app_t *self, tab_t *tab)
{
    self->current = tab ? (int)(tab - self->tabs.items) : -1;
}

/* The next free slot in self->tabs, reusing a closed tab's slot before
   growing. Growing is in tab_array_chunk-sized steps (DBJ_REALLOC), not
   all max_tabs slots up front -- every tab_t* this hands out stays valid
   across a later grow (realloc preserves contents, just moves them), and
   the only tab_t* held across frames elsewhere (hovered_close_tab,
   events.c's last_synced_tab) are only ever pointer-compared, never
   dereferenced, so a move never reaches a stale one. nullptr once
   max_tabs slots are all in use. */
[[nodiscard]] static tab_t *tab_array_get_next_free(app_t *self)
{
    for (int index = 0; index < self->tabs.count; index++)
        if (self->tabs.items[index].free)
        {
            self->tabs.items[index] = (tab_t){0};
            return &self->tabs.items[index];
        }

    if (self->tabs.count >= self->tabs.capacity)
    {
        if (self->tabs.capacity >= max_tabs)
            return nullptr;

        int newCapacity = self->tabs.capacity + tab_array_chunk;
        if (newCapacity > max_tabs)
            newCapacity = max_tabs;

        tab_t *grown = DBJ_REALLOC(self->tabs.items, (size_t)newCapacity * sizeof(*grown));
        if (!grown)
        {
            DBJ_FATAL_LOG("Out of memory: tab_array_get_next_free: failed to grow tab array to %d slots", newCapacity);
            exit(1);
        }
        self->tabs.items = grown;
        self->tabs.capacity = newCapacity;
    }

    tab_t *tab = &self->tabs.items[self->tabs.count++];
    *tab = (tab_t){0};
    return tab;
}

/* Frees the slot at index: releases its tab_t's resources (tab_release())
   and marks it free for tab_array_get_next_free to reuse. Logs and does
   nothing else if the slot is already free -- closing the same tab twice
   is a caller bug worth seeing, not silently tolerating. */
static void tab_array_remove(app_t *self, int index)
{
    tab_t *tab = &self->tabs.items[index];
    if (tab->free)
    {
        DBJ_WARN_LOG("tab_array_remove: slot %d is already free -- double close_tab()?", index);
        return;
    }
    tab_release(tab);
    tab->free = true;
}

static void add_tab_impl(app_t *self, const char *title, const char *logoSrc)
{
    tab_t *tab = tab_array_get_next_free(self);
    if (!tab)
    {
        DBJ_ERR_LOG("add_tab: no free tab slot (max_tabs reached)");
        return;
    }

    if (!fill_new_tab(tab, title, logoSrc))
    {
        tab_array_remove(self, (int)(tab - self->tabs.items));
        return;
    }

    set_current_tab_impl(self, tab);

    DBJ_LOG("add_tab: new tab ready, title='%s'", title);
}

static void close_tab_impl(app_t *self, tab_t *tab)
{
    if (tab == nullptr)
        return;

    if (hovered_close_tab == tab)
        hovered_close_tab = nullptr;

    bool wasCurrent = current_tab_impl(self) == tab;

    tab_array_remove(self, (int)(tab - self->tabs.items));

    if (wasCurrent)
    {
        tab_t *fallback = next_tab_impl(self, tab);
        if (!fallback)
            fallback = prev_tab_impl(self, tab);
        set_current_tab_impl(self, fallback);
    }
}

[[nodiscard]] static int max_tab_offset_impl(app_t *self)
{
    int tabsWidth = 0;
    for (tab_t *tab = first_tab_impl(self); tab; tab = next_tab_impl(self, tab))
        tabsWidth += tab_width(tab) + 2 * BORDER_PADDING;

    int visibleWidth = (WINDOW_W - BORDER_PADDING * 8 - 3 * BORDER_ICON_H) - MENU_BUTTON_WIDTH;

    int max = tabsWidth - visibleWidth;
    return max > 0 ? max : 0;
}

/* ---- public: locked wrappers -- the only functions assigned onto
   app_t's own fields. ---- */

static void app_add_tab(app_t *self, const char *title, const char *logoSrc)
{
    pthread_mutex_lock(&self->lock);
    add_tab_impl(self, title, logoSrc);
    pthread_mutex_unlock(&self->lock);
}

static void app_close_tab(app_t *self, tab_t *tab)
{
    pthread_mutex_lock(&self->lock);
    close_tab_impl(self, tab);
    pthread_mutex_unlock(&self->lock);
}

[[nodiscard]] static tab_t *app_current_tab(app_t *self)
{
    pthread_mutex_lock(&self->lock);
    tab_t *result = current_tab_impl(self);
    pthread_mutex_unlock(&self->lock);
    return result;
}

static void app_set_current_tab(app_t *self, tab_t *tab)
{
    pthread_mutex_lock(&self->lock);
    set_current_tab_impl(self, tab);
    pthread_mutex_unlock(&self->lock);
}

[[nodiscard]] static tab_t *app_first_tab(app_t *self)
{
    pthread_mutex_lock(&self->lock);
    tab_t *result = first_tab_impl(self);
    pthread_mutex_unlock(&self->lock);
    return result;
}

[[nodiscard]] static tab_t *app_last_tab(app_t *self)
{
    pthread_mutex_lock(&self->lock);
    tab_t *result = last_tab_impl(self);
    pthread_mutex_unlock(&self->lock);
    return result;
}

[[nodiscard]] static tab_t *app_next_tab(app_t *self, const tab_t *tab)
{
    pthread_mutex_lock(&self->lock);
    tab_t *result = next_tab_impl(self, tab);
    pthread_mutex_unlock(&self->lock);
    return result;
}

[[nodiscard]] static tab_t *app_prev_tab(app_t *self, const tab_t *tab)
{
    pthread_mutex_lock(&self->lock);
    tab_t *result = prev_tab_impl(self, tab);
    pthread_mutex_unlock(&self->lock);
    return result;
}

[[nodiscard]] static int app_max_tab_offset(app_t *self)
{
    pthread_mutex_lock(&self->lock);
    int result = max_tab_offset_impl(self);
    pthread_mutex_unlock(&self->lock);
    return result;
}

__attribute__((constructor))
static void app_constructor(void)
{
    the_app = (app_t){
        .current = -1,
        .add_tab = app_add_tab,
        .close_tab = app_close_tab,
        .current_tab = app_current_tab,
        .set_current_tab = app_set_current_tab,
        .first_tab = app_first_tab,
        .last_tab = app_last_tab,
        .next_tab = app_next_tab,
        .prev_tab = app_prev_tab,
        .max_tab_offset = app_max_tab_offset,
    };
    pthread_mutex_init(&the_app.lock, nullptr);
}

__attribute__((destructor))
static void app_destructor(void)
{
    pthread_mutex_destroy(&the_app.lock);
}

app_t *app_instance(void)
{
    return &the_app;
}
