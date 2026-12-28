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

#endif // SYSTEM_FONTS_H
