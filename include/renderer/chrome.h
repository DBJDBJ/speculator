#pragma once

#include "renderer/renderer.h"

extern const SDL_Color MAIN_COLOR;
extern const SDL_Color ACCENT_COLOR;

void init_image_elms(image_elms *elms);
void init_text_elms(image_elms *elms, TTF_Font *font, SDL_Color fg);

