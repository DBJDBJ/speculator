#pragma once

/* The @font-face files a page asks for always arrive after the page is shown, same as
   pictures.h's images -- see
   architecture/feasible/application/fonts_solution/fonts_solution.md. */

typedef struct tab_t tab_t;

/* All to be called on the main thread. */
void start_font_faces(tab_t *tab);
/* Puts the fonts that arrived since the last call onto their css_font_face, and restyles
   the whole page once any did. */
void update_font_faces(tab_t *tab);
/* To be called before the page of tab is freed. */
void cancel_font_faces(tab_t *tab);
/* Frees what cancelled threads have let go of; with wait, all of it. */
void collect_cancelled_font_faces(bool wait);

