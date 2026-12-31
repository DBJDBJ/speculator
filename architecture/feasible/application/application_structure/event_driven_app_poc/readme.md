# SDL2 event driven application

Minimal event driven SDL2 application for Linux, in C23.

A box follows the mouse and blinks on a 500 ms timer. Esc or closing the window quits.

## Files

| File | Role |
|---|---|
| `main.c` | entry point, only calls `app_run()` |
| `app.h` | the interface: `app_run()` |
| `app.c` | the application |
| `dbj_defer.h` | the `defer` macro, must be next to `app.c` |

## Build and run

Requires GCC 15, pkg-config and the SDL2 development package.

```sh
sudo apt install pkg-config libsdl2-dev
gcc -std=c23 -Wall -Wextra -O2 main.c app.c -o app $(pkg-config --cflags --libs sdl2)
./app
```

## Design

```
 input / window --+
                  +--> SDL queue --> SDL_WaitEvent --> dispatch --> handlers --> state + dirty
 timer thread ----+                       ^                                          |
   (SDL_PushEvent)                        +------------- render, if dirty <----------+
```

- The loop sleeps in `SDL_WaitEvent`. There is no frame loop.
- Handlers change state and set `dirty`. They never draw.
- `render()` is the only function that draws.
- The queue is drained before drawing, so a burst of events costs one redraw.
- Other threads never touch `app_t`. They only post events with `SDL_PushEvent`.

## Leaving

Every cause arrives as `SDL_QUIT`, and `dispatch()` then calls `app_leaving()`:

- closing the window, SIGINT and SIGTERM: SDL posts the event
- Esc and your own code, from any thread: `request_leave()` posts it

`app_leaving()` returns `true` to leave or `false` to stay. Returning `false` also ignores SIGTERM.
It is not called if `SDL_WaitEvent` fails.

## Adding an event

1. Input or window event: add a `case` in `dispatch()` and a handler.
2. Your own event: get a type from `SDL_RegisterEvents()`, keep it in `app_t`,
   post it with `SDL_PushEvent()`, and compare it in the `default:` branch of `dispatch()`.
   It is a runtime value, so it cannot be a `case` label.

## defer

`dbj_defer.h`:

```c
#pragma once

#define __DEFER__(F, V)      \
  auto void F(int*);         \
  [[gnu::cleanup(F)]] int V; \
  auto void F(int*)

#define defer __DEFER(__COUNTER__)
#define __DEFER(N) __DEFER_(N)
#define __DEFER_(N) __DEFER__(__DEFER_FUNCTION_ ## N, __DEFER_VARIABLE_ ## N)
```

Source: Jens Gustedt, <https://gustedt.wordpress.com/2025/01/06/simple-defer-ready-to-use/>

- GCC only: it uses nested functions, which Clang does not support.
- Each resource is released by a `defer` placed right after its successful acquisition.
- Blocks run in reverse order: timer, renderer, window, `SDL_Quit`.
- The block is a function body, so a `return` inside it leaves only the block.
- `exit()` does not run deferred blocks.