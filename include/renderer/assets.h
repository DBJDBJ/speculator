#pragma once

#include <SDL2/SDL.h>
#include <stdint.h>

/* The browser's own fixed images -- the UI icon set, plus the splash
   images shown on an empty tab -- #embed'd at compile time --
   architecture/feasible/application/embeded_assets/embeded_assets.md.
   ASSET_IMAGE_NONE (0) is not a real image: it fills an icon_elms slot
   a given instance does not use (renderer.h). */
typedef enum asset_image_id_t : uint8_t
{
    ASSET_IMAGE_NONE,
    ASSET_IMAGE_ADD,
    ASSET_IMAGE_HISTORY,
    ASSET_IMAGE_GITHUB,
    ASSET_IMAGE_DEBUG,
    ASSET_IMAGE_HELP,
    ASSET_IMAGE_SETTINGS2,
    ASSET_IMAGE_X,
    ASSET_IMAGE_EXIT,
    ASSET_IMAGE_LOGO,
    ASSET_IMAGE_LEFT,
    ASSET_IMAGE_MINUS_SQUARE,
    ASSET_IMAGE_RIGHT,
    ASSET_IMAGE_SETTINGS,
    ASSET_IMAGE_BACK,
    ASSET_IMAGE_FORWARD,
    ASSET_IMAGE_RELOAD,
    ASSET_IMAGE_STAR,
    ASSET_IMAGE_SEARCH,
    ASSET_IMAGE_STAR_FILLED,
    ASSET_IMAGE_HOME,
    ASSET_IMAGE_SPLASH,
    ASSET_IMAGE_SPLASH_TRANSPARENT,
    ASSET_IMAGE_COUNT
} asset_image_id_t;

/* Borrowed pointer, valid for the process's life (cached after the
   first call); nullptr for ASSET_IMAGE_NONE or if decoding ever fails.
   Main thread only, as with all SDL rendering -- same discipline
   renderer_instance() (renderer.h) already keeps. */
[[nodiscard]] SDL_Texture *assets_image_texture(asset_image_id_t id);

/* Freshly decoded surface, owned by the caller (SDL_FreeSurface it) --
   for the one caller that needs raw pixels rather than a GPU texture:
   SDL_SetWindowIcon (renderer.c), which runs before any SDL_Renderer
   exists to cache a texture against. nullptr for ASSET_IMAGE_NONE or
   if decoding ever fails. */
[[nodiscard]] SDL_Surface *assets_image_surface(asset_image_id_t id);
