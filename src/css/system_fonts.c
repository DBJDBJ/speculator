#include "css/system_fonts.h"
#include "renderer/renderer.h"
#include <dbj_log.h>
#include <dbj_str_view.h>

#include <fontconfig/fontconfig.h>
#include <dbj_defer.h>

#include <stddef.h>
#include <string.h>
#include <strings.h>

/* The file fontconfig considers the best match for name (NUL-terminated), copied into
   path, or nullptr if FcNameParse()/FcFontMatch()/the match's own file path all fail, or
   the resolved path does not fit path[0..pathSize). Caller already holds dbj_ttf_lock(). */
[[nodiscard]] static const char *resolve_via_fontconfig(const char *name, char *path, size_t pathSize)
{
    FcPattern *query = FcNameParse((const FcChar8 *)name);
    if (!query)
        return nullptr;
    defer { FcPatternDestroy(query); }

    FcConfigSubstitute(nullptr, query, FcMatchPattern);
    FcDefaultSubstitute(query);

    FcResult result;
    FcPattern *match = FcFontMatch(nullptr, query, &result);
    if (!match)
        return nullptr;
    defer { FcPatternDestroy(match); }

    FcChar8 *file = nullptr;
    if (FcPatternGetString(match, FC_FILE, 0, &file) != FcResultMatch)
        return nullptr;

    size_t length = strlen((const char *)file);
    if (length >= pathSize)
        return nullptr;
    memcpy(path, file, length + 1);
    return path;
}

/* One CSS generic keyword, resolved through fontconfig, logged either way. */
static void log_generic_match(const char *generic)
{
    char path[256];
    if (resolve_via_fontconfig(generic, path, sizeof path))
        DBJ_LOG("fontconfig: \"%s\" -> %s", generic, path);
    else
        DBJ_WARN_LOG("fontconfig: no usable match for \"%s\"", generic);
}

void log_system_font_probe(void)
{
    if (!FcInit())
    {
        DBJ_WARN_LOG("fontconfig: FcInit() failed, system font matching unavailable");
        return;
    }

    static const dbj_str_view generic[] = {
        DBJ_SS_INIT("sans-serif"), DBJ_SS_INIT("serif"), DBJ_SS_INIT("monospace")};
    for (size_t index = 0; index < sizeof generic / sizeof *generic; index++)
        log_generic_match(generic[index].data);
}

const char *system_font_match(css_font_cache *fontCache, const char *name, size_t nameLen)
{
    if (nameLen >= sizeof fontCache->entries[0].family)
        return nullptr; /* not a name this cache's fixed buffer can even hold */

    dbj_ttf_lock(); /* fontconfig's global state is shared across every tab's own loading
                        thread, same class of problem SDL_ttf already has. */
    defer { dbj_ttf_unlock(); }

    for (int index = 0; index < fontCache->count; index++)
        if (strlen(fontCache->entries[index].family) == nameLen &&
            !strncasecmp(fontCache->entries[index].family, name, nameLen))
            return fontCache->entries[index].path[0] ? fontCache->entries[index].path : nullptr;

    if (fontCache->count >= systemFontCacheMax)
        return nullptr; /* this page already named systemFontCacheMax distinct families */

    css_system_font_match *entry = &fontCache->entries[fontCache->count++];
    memcpy(entry->family, name, nameLen);
    entry->family[nameLen] = '\0';
    entry->path[0] = '\0';

    if (!FcInit())
        return nullptr;

    return resolve_via_fontconfig(entry->family, entry->path, sizeof entry->path);
}

const char *system_generic_font_path(const char *generic, char *path, size_t pathSize)
{
    dbj_ttf_lock();
    defer { dbj_ttf_unlock(); }

    if (!FcInit())
        return nullptr;

    return resolve_via_fontconfig(generic, path, pathSize);
}

const char *system_default_font_path(bool bold, char *path, size_t pathSize)
{
    if (system_generic_font_path(bold ? "Noto Sans:bold" : "Noto Sans", path, pathSize))
        return path;
    return system_generic_font_path(bold ? "sans-serif:bold" : "sans-serif", path, pathSize);
}
