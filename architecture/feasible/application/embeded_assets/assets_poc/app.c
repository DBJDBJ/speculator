#include "app.h"
#include "assets.h"

bool app_create(app_t self[static 1])
{
    constexpr int width  = 640;
    constexpr int height = 480;

    *self = (app_t){
        .position = { width / 2, height / 2 },
        .running  = true,
        .dirty    = true,
    };

    if (SDL_Init(SDL_INIT_VIDEO) != 0)
        return false;

    self->window = SDL_CreateWindow("assets_t", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, width, height, SDL_WINDOW_SHOWN);
    if (self->window == nullptr)
        return false;

    self->renderer = SDL_CreateRenderer(self->window, -1, 0);
    if (self->renderer == nullptr)
        return false;

    return assets_load(self->renderer);
}

void app_destroy(app_t self[static 1])
{
    assets_unload(); // textures go before their renderer
    if (self->renderer != nullptr) SDL_DestroyRenderer(self->renderer);
    if (self->window   != nullptr) SDL_DestroyWindow(self->window);
    SDL_Quit();
    *self = (app_t){};
}

static void app_render(app_t self[static 1])
{
    constexpr int size = 64;
    const SDL_Rect where = {
        self->position.x - size / 2, self->position.y - size / 2, size, size
    };

    SDL_SetRenderDrawColor(self->renderer, 0, 0, 0, 255);
    SDL_RenderClear(self->renderer);
    SDL_RenderCopy(self->renderer,
        assets_texture(self->pressed ? ASSET_DISC : ASSET_RING),
        nullptr, &where);
    SDL_RenderPresent(self->renderer);
    self->dirty = false;
}

// Returns false on a fatal error only.
[[nodiscard]] static bool app_on_event(app_t self[static 1],
                                       const SDL_Event event[static 1])
{
    switch (event->type) {
    case SDL_QUIT:
        self->running = false;
        break;
    case SDL_KEYDOWN:
        if (event->key.keysym.sym == SDLK_ESCAPE)
            self->running = false;
        break;
    case SDL_MOUSEMOTION:
        self->position = (SDL_Point){ event->motion.x, event->motion.y };
        self->dirty = true;
        break;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        self->pressed = event->type == SDL_MOUSEBUTTONDOWN;
        self->dirty = true;
        break;
    case SDL_RENDER_DEVICE_RESET: // Direct3D lost the textures
        if (!assets_load(self->renderer))
            return false;
        [[fallthrough]];
    case SDL_RENDER_TARGETS_RESET:
    case SDL_WINDOWEVENT:
        self->dirty = true;
        break;
    default:
        break;
    }
    return true;
}

// Sleeps until an event comes, drains the queue, then draws at most once.
bool app_run(app_t self[static 1])
{
    while (self->running) {
        if (self->dirty)
            app_render(self);

        SDL_Event event;
        if (!SDL_WaitEvent(&event))
            return false;
        do {
            if (!app_on_event(self, &event))
                return false;
        } while (self->running && SDL_PollEvent(&event));
    }
    return true;
}
