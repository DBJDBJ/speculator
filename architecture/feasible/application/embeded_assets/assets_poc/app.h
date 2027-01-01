#pragma once

#include <SDL.h>

typedef struct {
    SDL_Window   *window;
    SDL_Renderer *renderer;
    SDL_Point     position;
    bool          pressed;
    bool          running;
    bool          dirty;   // redraw needed
} app_t;

// On false, SDL_GetError() has the reason; app_destroy() is still required.
[[nodiscard]] bool app_create(app_t self[static 1]);

[[nodiscard]] bool app_run(app_t self[static 1]);

// Safe on a partly created app.
void app_destroy(app_t self[static 1]);
