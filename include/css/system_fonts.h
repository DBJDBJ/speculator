#pragma once

#include "css/parser.h"

/*
    system_fonts.h -- fontconfig access for
    architecture/feasible/application/fonts_solution/fonts_solution.md.
*/

/* Step 1: confirm fontconfig links and that FcFontMatch() resolves the CSS generic
   keywords (sans-serif, serif, monospace) to a real file on this machine, logged once
   at startup. */
void log_system_font_probe(void);

/* Steps 4-5: resolves one CSS font-family name (name need not be NUL-terminated; it is
   exactly nameLen bytes) against this machine's installed fonts, caching the result in
   fontCache so a page never asks fontconfig the same name twice. Returns a pointer that
   lives as long as fontCache itself (a page's tab_t, in practice), or nullptr if fontconfig
   found no match, the name does not fit the cache's fixed buffers, or the cache already
   holds systemFontCacheMax distinct names. Takes dbj_ttf_lock(): fontconfig's global state
   is no safer across this project's per-tab loading threads than SDL_ttf's own is. */
[[nodiscard]] const char *system_font_match(css_font_cache *fontCache, const char *name, size_t nameLen);

/* Resolves one CSS generic family name (e.g. "sans-serif") to a file fontconfig
   considers the best match -- the same mechanism system_font_match() uses for a
   page's own font-family lookups, for a caller with no per-tab css_font_cache of its
   own (chrome UI text, not page content). Returns path, or nullptr on the same
   conditions as system_font_match(). Takes dbj_ttf_lock() itself; not recursive,
   same discipline as every other SDL_ttf/fontconfig call in this codebase. */
[[nodiscard]] const char *system_generic_font_path(const char *generic, char *path, size_t pathSize);

/* The file for Speculator's own default sans-serif face, used both for chrome UI text and
   as page content's last-resort fallback: "Noto Sans" if this machine has it, else
   fontconfig's own closest match for the generic "sans-serif" alias, which every machine
   fontconfig runs on resolves to something (see log_system_font_probe() above). bold asks
   for that face's bold cut the same way. Returns path, or nullptr only if FcInit() itself
   fails. Takes dbj_ttf_lock() itself, via system_generic_font_path(). */
[[nodiscard]] const char *system_default_font_path(bool bold, char *path, size_t pathSize);

