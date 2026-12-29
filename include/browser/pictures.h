#pragma once

/* The pictures of a page arrive after the page is shown.
   See architecture/feasible/application/pictures_after_page/pictures_after_page.md. */

typedef struct tab_t tab_t;

/* All to be called on the main thread. */
void start_pictures(tab_t *tab);
/* Puts the pictures that arrived since the last call in the page of tab. */
void update_pictures(tab_t *tab);
/* To be called before the page of tab is freed. */
void cancel_pictures(tab_t *tab);
/* Frees what cancelled threads have let go of; with wait, all of it. */
void collect_cancelled_pictures(bool wait);

