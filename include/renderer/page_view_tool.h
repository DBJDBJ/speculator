#pragma once

#include <SDL2/SDL.h>

#include <stdatomic.h>

typedef struct page_t page_t;

/* Page View: DBJ's own stand-in for "Page to Image" (no clipboard-image work needed) and
   now also the shared tool all three of us (DBJ, CLAUDE, Speculus) use to judge a rendering
   fix -- screenshot it, CLAUDE reads the picture. One-shot, paint-time only: the whole page,
   cut into side-by-side columns like a newspaper, each scaled down so the lot fits one
   screen. No layout/geometry change at all -- the same layout_node tree is painted several
   times, once per column, at a different scrollY and a different screen slot. See
   architecture/feasible/CATEGORIZATION_AND_ORDERING.md; no AADR for this one, DBJ asked for
   it quick.

   One tool in the process, same shape as tab_bar_t/status_bar_t/search_bar_t (CLAUDE.md's
   "Function pointers are not OOP"): plain data, reached through page_view_tool_instance(),
   its own free functions take it as self. A toggle, not a per-page flag -- only the current
   tab's page is ever on screen to turn into columns, so one process-wide on/off is enough;
   switching tabs while it is on just re-paints whatever tab is now current in columns too. */
typedef struct page_view_tool_t
{
    bool active;
    double scale; /* the scale in effect for the paint call under way right now -- 1.0
                      whenever Page View is off or between column passes; src/renderer/
                      layout.c's own visibility culling reads this instead of comparing
                      raw WINDOW_W/WINDOW_H, which are in device pixels, not this scale's
                      logical ones */

    /* "Save Page View As..." runs its native file dialog and PNG write on its own SDL_Thread
       (src/renderer/page_view_tool.c's save_worker()) instead of the main thread, so the
       event loop keeps pumping and painting while the dialog is up -- blocking it there once
       froze mouse input everywhere, not just in Speculator's own window. The worker writes
       the result here, then wake_post()s; page_view_tool_poll() (called once a frame from
       render_page(), src/renderer/page.c) is the only reader, same one-writer-then-a-flag
       discipline src/browser/pictures.c's picture_load uses, so nothing here needs a lock. */
    atomic_bool saveResultReady;
    bool saveResultWarning;
    char saveResultMessage[256];

    /* Set while save_worker() is in flight, cleared when it finishes -- one save at a time is
       all "Save Page View As..." ever needs, so its job struct is a static in page_view_tool.c,
       not heap: this flag is what stands in for that single slot's ownership, guarding against
       a second click starting a second thread over the same static storage. */
    atomic_bool saving;
} page_view_tool_t;

/* The one page_view_tool_t in the process -- see this header's own doc comment for why a
   single toggle, not a per-page one, is enough. No mutex, same reasoning as status_bar_t:
   touched by the main thread only, checked against that in debug builds only. */
[[nodiscard]] page_view_tool_t *page_view_tool_instance(void);

/* Flips active. page may be nullptr (no current tab); when it isn't, its scrollY resets to
   0 so turning Page View off lands back at the top, not wherever a column paint left it.
   Leaves a status-bar notice either way -- see src/renderer/status_bar.c. */
void page_view_toggle(page_t *page);

/* Called from render_page() (src/renderer/page.c) instead of page->render(...) followed by
   page->draw_scrollbar(...): paints normally when the tool is off, or the column layout
   described above when it is on. Restores page->scrollY and the renderer's own scale/viewport
   to what they were before returning, either way. */
void page_view_paint(page_t *page);

/* "Save Page View As..." on the page context menu, shown only while the tool is active.
   Repaints the column layout once more on its own, with no chrome over it, reads those
   pixels back, asks where to put them with a native save dialog (shells out to zenity --
   nothing in this codebase owns a file-save dialog of its own), and writes a PNG there.
   Leaves a status-bar notice either way -- see src/renderer/status_bar.c. page may be
   nullptr; does nothing then. */
void page_view_save_as(page_t *page);

/* Drains a result left by page_view_save_as()'s background thread, if one is waiting, as a
   status-bar notice. Call once a frame, unconditionally (render_page(), src/renderer/page.c
   already does) -- cheap when nothing is waiting, just one atomic load. */
void page_view_tool_poll(void);

/* Silently turns Page View off, no status notice -- called on navigating to a new URL and on
   switching tabs (src/browser/tabs.c's navigate_tab(), src/browser/tabbar.c's
   tab_bar_set_current()), so it never outlives the page it was judging without the person
   realizing it is still on. A no-op when already off. */
void page_view_reset(void);
