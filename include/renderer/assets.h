#pragma once

#include <SDL2/SDL.h>
#include <stdint.h>

/* The browser's own fixed UI icon set, #embed'd at compile time --
   architecture/feasible/application/embeded_assets/embeded_assets.md.
   ASSET_ICON_NONE (0) is not a real icon: it fills an icon_elms slot
   a given instance does not use (renderer.h). */
typedef enum asset_icon_id_t : uint8_t
{
    ASSET_ICON_NONE,
    ASSET_ICON_ADD,
    ASSET_ICON_HISTORY,
    ASSET_ICON_GITHUB,
    ASSET_ICON_DEBUG,
    ASSET_ICON_HELP,
    ASSET_ICON_SETTINGS2,
    ASSET_ICON_X,
    ASSET_ICON_EXIT,
    ASSET_ICON_LOGO,
    ASSET_ICON_LEFT,
    ASSET_ICON_MINUS_SQUARE,
    ASSET_ICON_RIGHT,
    ASSET_ICON_SETTINGS,
    ASSET_ICON_BACK,
    ASSET_ICON_FORWARD,
    ASSET_ICON_RELOAD,
    ASSET_ICON_STAR,
    ASSET_ICON_SEARCH,
    ASSET_ICON_STAR_FILLED,
    ASSET_ICON_HOME,
    ASSET_ICON_COUNT
} asset_icon_id_t;

/* Borrowed pointer, valid for the process's life (cached after the
   first call); nullptr for ASSET_ICON_NONE or if decoding ever fails.
   Main thread only, as with all SDL rendering -- same discipline
   renderer_instance() (renderer.h) already keeps. */
[[nodiscard]] SDL_Texture *assets_icon_texture(asset_icon_id_t id);
