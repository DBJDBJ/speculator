#pragma once

#include <SDL2/SDL.h>

/* The address bar's own typed text, selection, caret, cached render
   textures, and which row (if any) of its suggestion dropdown is shown
   and picked. Plain data, reached through search_bar_instance() and a
   local pointer at the top of whichever function needs it -- the same
   shape renderer_t's window/renderer pair uses (renderer/renderer.h),
   since nothing here has more than one implementation either: see
   CLAUDE.md's "Function pointers are not OOP" for the rule behind it.

   No mutex, on purpose: like tab_bar_t (browser/tabbar.h), a
   search_bar_t is meant to be touched by the main thread only -- no
   background thread (the page loader, the picture or font-face
   threads) ever touches it. Because this is a global reachable from
   anywhere, search_bar_instance() checks this on every call in debug
   builds only; a release build skips the check entirely, not just its
   consequence. */
typedef struct search_bar_t
{
    bool r1;
    bool selected;
    int dth;
    int dtw;
    int th;
    int tw;
    /* Byte offset into text where the next insert/backspace/arrow-key
       acts, 0..strlen(text). Kept in range by whoever changes text or
       moves it: clamped in place, never validated on read. */
    int cursor;
    char *text;
    char *defaultText;
    SDL_Texture *t1;
    SDL_Texture *t2;
    bool showSuggestions;
    int selectedSuggestion; /* row index into the dropdown, or -1 when none is picked */
} search_bar_t;

/* The one search_bar_t in the process -- see this header's own doc
   comment, just above the struct, for why it is guarded the way it is. */
[[nodiscard]] search_bar_t *search_bar_instance(void);
