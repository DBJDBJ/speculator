#pragma once

#include <SDL2/SDL.h>

/* The status bar's message area: SPECULATOR_COPYRIGHT is shown once every
   segment is empty. Three segments are wired up today, in outranking
   order -- set_status_prompt()'s own, persistent and highest-priority
   (segments[2]), for a question key_down() is waiting on an answer to;
   set_status_message()'s own, persistent (segments[0]); show_status_notice()'s
   own, timed (segments[1]) -- sized to STATUS_BAR_MAX_SEGMENTS, not just 3, so
   a fourth column can be added later -- its own setter, its own index --
   without widening the type again; draw_status_bar()'s own layout math
   (src/renderer/status_bar.c) would still have to grow with it, there being
   nothing to leave in advance for that part.
   The narrow left column (heap use vs. capacity) is computed fresh
   every frame from dbj_alloc and keeps no state here.

   Plain data, reached through status_bar_instance() and a local
   pointer at the top of whichever function needs it -- the same shape
   renderer_t/tab_bar_t/search_bar_t use. Declared here, not kept
   file-private to status_bar.c: nothing outside that file happens to
   touch a segment directly today, but that is not something this
   header can know stays true -- see CLAUDE.md's "Function pointers are
   not OOP" for the rule this follows.

   No mutex, on purpose: like tab_bar_t/search_bar_t, a status_bar_t is
   meant to be touched by the main thread only -- every caller today
   (tabs.c's update_tab_loads, events.c's empty_cache, app.c's
   draw_frame/anything_animating) already runs there. Because this is a
   global reachable from anywhere, status_bar_instance() checks this on
   every call in debug builds only; a release build skips the check
   entirely, not just its consequence. */
enum { STATUS_BAR_MAX_SEGMENTS = 4 };

typedef struct status_bar_segment_t
{
    char text[160];
    bool isWarning;
    Uint32 expiresAtTicks; /* 0: never expires (set_status_message's own segment) */
} status_bar_segment_t;

typedef struct status_bar_t
{
    status_bar_segment_t segments[STATUS_BAR_MAX_SEGMENTS];
} status_bar_t;

/* The one status_bar_t in the process -- see this header's own doc
   comment, just above the struct, for why it is guarded the way it is. */
[[nodiscard]] status_bar_t *status_bar_instance(void);
