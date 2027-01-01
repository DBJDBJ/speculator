#include "renderer/assets.h"
#include "renderer/renderer.h"
#include "renderer/help_page.h"

#include <SDL2/SDL_image.h>

#if !defined(__has_embed)
#error "#embed is required: GCC 15+ or Clang 19+"
#endif

/* The singleton: one decoded-texture cache, indexed by asset_image_id_t.
   Private to this file -- nothing outside ever needs the pointer
   itself, only "the texture for this id"
   (architecture/feasible/application/embeded_assets/embeded_assets.md). */
typedef struct
{
    SDL_Texture *textures[ASSET_IMAGE_COUNT];
} assets_t;

[[nodiscard]] static assets_t *assets(void)
{
    static assets_t instance = {};
    return &instance;
}

struct image_bytes
{
    const unsigned char *data;
    int size;
};

/* One function-local static array per image, #embed'd once; a table of
   spans indexed by asset_image_id_t, built from them. ASSET_IMAGE_NONE's
   entry is left at its zero default (nullptr, 0) on purpose. */
static const struct image_bytes *image_table(void)
{
    static const unsigned char add_bytes[] = {
#embed "../../assets/icons/add.png"
    };
    static const unsigned char history_bytes[] = {
#embed "../../assets/icons/history.png"
    };
    static const unsigned char github_bytes[] = {
#embed "../../assets/icons/github.png"
    };
    static const unsigned char debug_bytes[] = {
#embed "../../assets/icons/debug.png"
    };
    static const unsigned char help_bytes[] = {
#embed "../../assets/icons/help.png"
    };
    static const unsigned char settings2_bytes[] = {
#embed "../../assets/icons/settings2.png"
    };
    static const unsigned char x_bytes[] = {
#embed "../../assets/icons/x.png"
    };
    static const unsigned char exit_bytes[] = {
#embed "../../assets/icons/exit.png"
    };
    static const unsigned char logo_bytes[] = {
#embed "../../assets/icons/logo.png"
    };
    static const unsigned char left_bytes[] = {
#embed "../../assets/icons/left.png"
    };
    static const unsigned char minus_square_bytes[] = {
#embed "../../assets/icons/minus-square.png"
    };
    static const unsigned char right_bytes[] = {
#embed "../../assets/icons/right.png"
    };
    static const unsigned char settings_bytes[] = {
#embed "../../assets/icons/settings.png"
    };
    static const unsigned char back_bytes[] = {
#embed "../../assets/icons/back.png"
    };
    static const unsigned char forward_bytes[] = {
#embed "../../assets/icons/forward.png"
    };
    static const unsigned char reload_bytes[] = {
#embed "../../assets/icons/reload.png"
    };
    static const unsigned char star_bytes[] = {
#embed "../../assets/icons/star.png"
    };
    static const unsigned char search_bytes[] = {
#embed "../../assets/icons/search.png"
    };
    static const unsigned char star_filled_bytes[] = {
#embed "../../assets/icons/star_filled.png"
    };
    static const unsigned char home_bytes[] = {
#embed "../../assets/icons/home.png"
    };
    static const unsigned char splash_bytes[] = {
#embed "../../assets/speculator/speculator-splash.png"
    };
    static const unsigned char splash_transparent_bytes[] = {
#embed "../../assets/speculator/speculator-transparent-splash.png"
    };

    static const struct image_bytes table[ASSET_IMAGE_COUNT] = {
        [ASSET_IMAGE_ADD]          = { add_bytes,          sizeof add_bytes },
        [ASSET_IMAGE_HISTORY]      = { history_bytes,      sizeof history_bytes },
        [ASSET_IMAGE_GITHUB]       = { github_bytes,       sizeof github_bytes },
        [ASSET_IMAGE_DEBUG]        = { debug_bytes,        sizeof debug_bytes },
        [ASSET_IMAGE_HELP]         = { help_bytes,         sizeof help_bytes },
        [ASSET_IMAGE_SETTINGS2]    = { settings2_bytes,    sizeof settings2_bytes },
        [ASSET_IMAGE_X]            = { x_bytes,            sizeof x_bytes },
        [ASSET_IMAGE_EXIT]         = { exit_bytes,         sizeof exit_bytes },
        [ASSET_IMAGE_LOGO]         = { logo_bytes,         sizeof logo_bytes },
        [ASSET_IMAGE_LEFT]         = { left_bytes,         sizeof left_bytes },
        [ASSET_IMAGE_MINUS_SQUARE] = { minus_square_bytes, sizeof minus_square_bytes },
        [ASSET_IMAGE_RIGHT]        = { right_bytes,        sizeof right_bytes },
        [ASSET_IMAGE_SETTINGS]     = { settings_bytes,     sizeof settings_bytes },
        [ASSET_IMAGE_BACK]         = { back_bytes,         sizeof back_bytes },
        [ASSET_IMAGE_FORWARD]      = { forward_bytes,      sizeof forward_bytes },
        [ASSET_IMAGE_RELOAD]       = { reload_bytes,       sizeof reload_bytes },
        [ASSET_IMAGE_STAR]         = { star_bytes,         sizeof star_bytes },
        [ASSET_IMAGE_SEARCH]       = { search_bytes,       sizeof search_bytes },
        [ASSET_IMAGE_STAR_FILLED]  = { star_filled_bytes,  sizeof star_filled_bytes },
        [ASSET_IMAGE_HOME]         = { home_bytes,         sizeof home_bytes },
        [ASSET_IMAGE_SPLASH]             = { splash_bytes,             sizeof splash_bytes },
        [ASSET_IMAGE_SPLASH_TRANSPARENT] = { splash_transparent_bytes, sizeof splash_transparent_bytes },
    };
    return table;
}

SDL_Texture *assets_image_texture(asset_image_id_t id)
{
    assets_t *self = assets();
    if (self->textures[id])
        return self->textures[id];

    struct image_bytes bytes = image_table()[id];
    if (!bytes.data)
        return nullptr;

    SDL_Surface *surface = IMG_Load_RW(SDL_RWFromConstMem(bytes.data, bytes.size), 1);
    if (!surface)
        return nullptr;

    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer_instance()->renderer, surface);
    SDL_FreeSurface(surface);
    self->textures[id] = texture;
    return texture;
}

SDL_Surface *assets_image_surface(asset_image_id_t id)
{
    struct image_bytes bytes = image_table()[id];
    if (!bytes.data)
        return nullptr;

    return IMG_Load_RW(SDL_RWFromConstMem(bytes.data, bytes.size), 1);
}

const char *assets_help_page_html(size_t *size)
{
    static const unsigned char help_bytes[] = {
#embed "../../assets/html/help.html"
    };
    *size = sizeof help_bytes;
    return (const char *)help_bytes;
}
