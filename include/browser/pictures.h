#ifndef BROWSER_PICTURES_H
#define BROWSER_PICTURES_H

/* The pictures of a page arrive after the page is shown.
   See architecture/feasible/application/pictures_after_page/pictures_after_page.md. */

typedef struct Tab Tab;

/* All to be called on the main thread. */
void startPictures(Tab *tab);
/* Puts the pictures that arrived since the last call in the page of tab. */
void updatePictures(Tab *tab);
/* To be called before the page of tab is freed. */
void cancelPictures(Tab *tab);
/* Frees what cancelled threads have let go of; with wait, all of it. */
void collectCancelledPictures(bool wait);

#endif
