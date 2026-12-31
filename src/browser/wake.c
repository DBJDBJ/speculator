#include "browser/wake.h"

#include <SDL2/SDL.h>

static Uint32 wakeEventType = (Uint32)-1;

void wake_init(void)
{
    wakeEventType = SDL_RegisterEvents(1);
}

void wake_post(void)
{
    if (wakeEventType == (Uint32)-1)
        return;
    SDL_Event event = {.type = wakeEventType};
    SDL_PushEvent(&event);
}
