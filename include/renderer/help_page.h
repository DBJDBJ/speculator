#pragma once

#include <stddef.h>

/* F1 (browser/events.c) opens a new tab navigated to this sentinel src;
   load_tab() (browser/tabs.c) recognizes it and calls
   assets_help_page_html() below instead of fetch_url_sync() -- there is
   nothing to fetch, the page is already in memory. Not a real URL
   scheme: never resolved, never reaches network/network.c --
   architecture/feasible/application/embeded_assets/embeded_assets.md. */
constexpr char HELP_PAGE_URL[] = "speculator://help";

/* assets/html/help.html, #embed'd -- implemented in renderer/assets.c
   alongside the icon/image cache, since both own the same #embed'd
   bytes, but this one needs no SDL: a borrowed pointer, valid for the
   process's life, no null terminator implied; *size is the byte count. */
[[nodiscard]] const char *assets_help_page_html(size_t *size);
