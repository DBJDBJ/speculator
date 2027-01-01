#pragma once

#include <SDL.h>
#include <stdint.h>

typedef enum asset_id_t : uint8_t { // C23: fixed underlying type
    ASSET_RING,
    ASSET_DISC,
    ASSET_COUNT
} asset_id_t;

// assets_t and its single instance are private to assets.c.
// Main thread only, as with all SDL rendering.

// Call again to reload. SDL_Renderer is an incomplete type, so
// [static 1] is illegal for it; gnu::nonnull does that job.
[[nodiscard, gnu::nonnull]] bool assets_load(SDL_Renderer *renderer);

// Borrowed pointer: valid until assets_unload() or the next assets_load().
[[nodiscard]] SDL_Texture *assets_texture(asset_id_t id);

// Call before the renderer is destroyed.
void assets_unload(); // C23: () means (void)
