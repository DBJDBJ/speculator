#include "CSS/system_fonts.h"
#include "utils/dbj_browser_log.h"

#include <fontconfig/fontconfig.h>
#include <dbj_defer.h>

#include <stddef.h>

/* One CSS generic keyword, resolved through fontconfig, logged either way. */
static void logGenericMatch(const char *generic)
{
    FcPattern *query = FcNameParse((const FcChar8 *)generic);
    if (!query)
    {
        DBJ_WARN_LOG("fontconfig: FcNameParse(\"%s\") failed", generic);
        return;
    }
    defer { FcPatternDestroy(query); }

    FcConfigSubstitute(nullptr, query, FcMatchPattern);
    FcDefaultSubstitute(query);

    FcResult result;
    FcPattern *match = FcFontMatch(nullptr, query, &result);
    if (!match)
    {
        DBJ_WARN_LOG("fontconfig: no match for \"%s\" (FcResult %d)", generic, result);
        return;
    }
    defer { FcPatternDestroy(match); }

    FcChar8 *file = nullptr;
    if (FcPatternGetString(match, FC_FILE, 0, &file) == FcResultMatch)
        DBJ_LOG("fontconfig: \"%s\" -> %s", generic, (const char *)file);
    else
        DBJ_WARN_LOG("fontconfig: match for \"%s\" has no file path", generic);
}

void logSystemFontProbe(void)
{
    if (!FcInit())
    {
        DBJ_WARN_LOG("fontconfig: FcInit() failed, system font matching unavailable");
        return;
    }

    static const char *generic[] = {"sans-serif", "serif", "monospace"};
    for (size_t index = 0; index < sizeof generic / sizeof *generic; index++)
        logGenericMatch(generic[index]);
}
