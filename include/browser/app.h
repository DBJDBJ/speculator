#pragma once

/* Runs Speculator until something ends it -- the window's close button,
   Ctrl+W on the last tab, or SDL_WaitEvent itself failing -- and returns
   the process exit code. main() (src/main.c) is nothing but this call:
   setup, the event-driven loop, and the matching teardown all live here,
   named and in one place, instead of inline in main() itself -- see
   architecture/feasible/application/application_structure/
   application_structure.md. */
[[nodiscard]] int app_run(int argc, char *argv[static argc + 1]);
