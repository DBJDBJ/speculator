// Event-driven SDL2 application with an assets_t singleton. C23, GCC 15+.
//
// Build, MSYS2 or Linux:
//   gcc -std=c23 -Wall -Wextra main.c app.c assets.c -o app $(sdl2-config --cflags --libs)
//
// Mouse moves the ring, button down fills it, Esc quits.

#include "app.h"

#include <stdlib.h>

// SDL on Windows needs exactly this signature.
int main([[maybe_unused]] int argc, [[maybe_unused]] char *argv[])
{
    app_t app;
    const bool ok = app_create(&app) && app_run(&app);
    if (!ok)
        SDL_Log("fatal: %s", SDL_GetError()); // before destroy can change it
    app_destroy(&app);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
