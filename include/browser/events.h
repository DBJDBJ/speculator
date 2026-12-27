#ifndef BROWSER_EVENTS_H
#define BROWSER_EVENTS_H

#include <SDL2/SDL.h>

void handleEvent(SDL_Event event, int *running);
void syncAddressBarText(void);
void drawContextMenu(void);

#endif
