#pragma once

/* Lets any thread wake the main loop out of its SDL_WaitEvent sleep, the
   same way an input or window event already does -- see
   architecture/feasible/application/application_structure/application_structure.md.
   wake_init() must run once, after SDL's video subsystem is up and before
   any background thread can call wake_post(); the main loop itself never
   calls wake_post(), only wakes because of it. Before wake_init() has run,
   wake_post() does nothing. */
void wake_init(void);
void wake_post(void);
