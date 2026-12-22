#ifndef BROWSER_EVENTS_H
#define BROWSER_EVENTS_H

#include <SDL2/SDL.h>

void handleEvent(SDL_Event event, int *running);
SDL_HitTestResult chromeHitTest(SDL_Window *win, const SDL_Point *area, void *data);
void syncAddressBarText(void);

#endif
