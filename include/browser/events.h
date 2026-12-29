#pragma once

#include <SDL2/SDL.h>

void handle_event(SDL_Event event, bool *running);
void sync_address_bar_text(void);
void draw_context_menu(void);

