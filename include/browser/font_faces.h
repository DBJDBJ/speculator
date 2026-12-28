#ifndef BROWSER_FONT_FACES_H
#define BROWSER_FONT_FACES_H

/* The @font-face files render_fonts asks for arrive after the page is shown, same as
   pictures.h's images -- see
   architecture/feasible/application/fonts_solution/fonts_solution.md. */

typedef struct Tab Tab;

/* All to be called on the main thread. */
void startFontFaces(Tab *tab);
/* Puts the fonts that arrived since the last call onto their css_font_face, and restyles
   the whole page once any did. */
void updateFontFaces(Tab *tab);
/* To be called before the page of tab is freed. */
void cancelFontFaces(Tab *tab);
/* Frees what cancelled threads have let go of; with wait, all of it. */
void collectCancelledFontFaces(bool wait);

#endif
