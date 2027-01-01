#include "assets.h"

#include <stddef.h>

#if !defined(__has_embed)
#error "#embed is required: GCC 15+ or Clang 19+"
#endif

typedef struct {
    SDL_Texture *textures[ASSET_COUNT];
} assets_t;

// The singleton. The only instance lives here and starts zeroed.
// Use it from the main thread only, as with all SDL rendering.
[[nodiscard]] static assets_t *assets()
{
    static assets_t instance = {};       // C23: empty initialiser
    return &instance;
}

void assets_unload()
{
    auto self = assets();                // C23: type inference
    for (size_t i = 0; i < ASSET_COUNT; ++i)
        if (self->textures[i] != nullptr)
            SDL_DestroyTexture(self->textures[i]);
    *self = (assets_t){};
}

// Bytes are in the executable; no files are opened at run time.
bool assets_load(SDL_Renderer *renderer)
{
    static const unsigned char ring[] = {
#embed "assets/ring.bmp"
    };
    static const unsigned char disc[] = {
#embed "assets/disc.bmp"
    };

    constexpr size_t bmp_header_size = 54;
    static_assert(sizeof ring > bmp_header_size); // C23: no message needed
    static_assert(sizeof disc > bmp_header_size);

    static const struct {
        const unsigned char *data;
        int size;
    } files[ASSET_COUNT] = {
        [ASSET_RING] = { ring, sizeof ring },
        [ASSET_DISC] = { disc, sizeof disc },
    };

    assets_unload(); // makes a reload safe

    for (size_t i = 0; i < ASSET_COUNT; ++i) {
        // 1 = SDL closes the stream
        auto surface = SDL_LoadBMP_RW(
            SDL_RWFromConstMem(files[i].data, files[i].size), 1);
        if (surface == nullptr)
            return false;

        auto texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_FreeSurface(surface);
        if (texture == nullptr)
            return false;

        assets()->textures[i] = texture;
    }
    return true;
}

SDL_Texture *assets_texture(asset_id_t id)
{
    SDL_assert(id < ASSET_COUNT);
    return assets()->textures[id];
}
