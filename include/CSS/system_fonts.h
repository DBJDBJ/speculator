#ifndef SYSTEM_FONTS_H
#define SYSTEM_FONTS_H

#include "CSS/parser.h"

/*
    system_fonts.h -- fontconfig access for
    architecture/feasible/application/fonts_solution/fonts_solution.md.
*/

/* Step 1: confirm fontconfig links and that FcFontMatch() resolves the CSS generic
   keywords (sans-serif, serif, monospace) to a real file on this machine, logged once
   at startup. */
void logSystemFontProbe(void);

/* Steps 4-5: resolves one CSS font-family name (name need not be NUL-terminated; it is
   exactly nameLen bytes) against this machine's installed fonts, caching the result in
   fontCache so a page never asks fontconfig the same name twice. Returns a pointer that
   lives as long as fontCache itself (a page's Tab, in practice), or nullptr if fontconfig
   found no match, the name does not fit the cache's fixed buffers, or the cache already
   holds systemFontCacheMax distinct names. Takes dbj_ttf_lock(): fontconfig's global state
   is no safer across this project's per-tab loading threads than SDL_ttf's own is. */
const char *systemFontMatch(FontCache *fontCache, const char *name, size_t nameLen);

/* Resolves one CSS generic family name (e.g. "sans-serif") to a file fontconfig
   considers the best match -- the same mechanism systemFontMatch() uses for a
   page's own font-family lookups, for a caller with no per-tab FontCache of its
   own (chrome UI text, not page content). Returns path, or nullptr on the same
   conditions as systemFontMatch(). Takes dbj_ttf_lock() itself; not recursive,
   same discipline as every other SDL_ttf/fontconfig call in this codebase. */
const char *systemGenericFontPath(const char *generic, char *path, size_t pathSize);

#endif // SYSTEM_FONTS_H
