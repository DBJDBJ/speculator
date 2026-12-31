#include <SDL.h>
#include <stdlib.h>
#include "app.h"
#include "dbj_defer.h"

typedef struct {
    SDL_Window   *window;
    SDL_Renderer *renderer;
    SDL_Point     mouse;
    Uint32        tick_event; // registered user event type
    bool          blink;
    bool          dirty;      // redraw needed
    bool          running;
} app_t;

// ---- event source: runs on the SDL timer thread, only posts, never touches app state
static Uint32 on_timer(Uint32 interval, void *param)
{
    SDL_Event e = { .type = (Uint32)(uintptr_t)param };
    SDL_PushEvent(&e); // thread safe
    return interval;   // re-arm
}

// ask to leave: only posts, safe from any thread
static void request_leave(void)
{
    SDL_Event e = { .type = SDL_QUIT };
    SDL_PushEvent(&e);
}

// ---- the app is about to leave: true = leave, false = stay
// every cause arrives here as SDL_QUIT: window close, SIGINT, SIGTERM, request_leave()
static bool app_leaving(app_t *app)
{
    (void)app;
    // save state, ask "unsaved changes?", stop workers ...
    // SDL resources are released by the defer blocks in app_run()
    return true;
}

// ---- handlers: change state, mark dirty, never draw
static void on_key(app_t *, const SDL_KeyboardEvent *e)
{
    if (e->keysym.sym == SDLK_ESCAPE) request_leave();
}

static void on_motion(app_t *app, const SDL_MouseMotionEvent *e)
{
    app->mouse = (SDL_Point){ e->x, e->y };
    app->dirty = true;
}

static void on_window(app_t *app, const SDL_WindowEvent *e)
{
    switch (e->event) {
    case SDL_WINDOWEVENT_EXPOSED:
    case SDL_WINDOWEVENT_SIZE_CHANGED:
        app->dirty = true;
        break;
    }
}

static void on_tick(app_t *app)
{
    app->blink = !app->blink;
    app->dirty = true;
}

static void dispatch(app_t *app, const SDL_Event *e)
{
    switch (e->type) {
    case SDL_QUIT:        app->running = !app_leaving(app); break;
    case SDL_KEYDOWN:     on_key(app, &e->key);         break;
    case SDL_MOUSEMOTION: on_motion(app, &e->motion);   break;
    case SDL_WINDOWEVENT: on_window(app, &e->window);   break;
    default:
        // user event types are runtime values, so not a case label
        if (e->type == app->tick_event) on_tick(app);
    }
}

// ---- the only place that draws
static void render(app_t *app)
{
    SDL_SetRenderDrawColor(app->renderer, 255, 255, 255, 255);
    SDL_RenderClear(app->renderer);

    SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 255);
    SDL_Rect box = { app->mouse.x - 20, app->mouse.y - 20, 40, 40 };
    if (app->blink) SDL_RenderFillRect(app->renderer, &box);
    else            SDL_RenderDrawRect(app->renderer, &box);

    SDL_RenderPresent(app->renderer);
    app->dirty = false;
}

static int run(app_t *app)
{
    SDL_Event e;
    while (app->running) {
        if (!SDL_WaitEvent(&e)) {           // sleep until something happens
            SDL_Log("SDL_WaitEvent: %s", SDL_GetError());
            return EXIT_FAILURE;
        }
        do dispatch(app, &e);               // drain the queue
        while (app->running && SDL_PollEvent(&e));

        if (app->running && app->dirty) render(app); // one redraw per batch
    }
    return EXIT_SUCCESS;
}

static int fail(const char *what)
{
    SDL_Log("%s: %s", what, SDL_GetError());
    return EXIT_FAILURE;
}

int app_run(void)
{
    app_t app = { .mouse = { 320, 240 }, .dirty = true, .running = true };

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) return fail("SDL_Init");
    defer { SDL_Quit(); }

    app.tick_event = SDL_RegisterEvents(1);
    if (app.tick_event == (Uint32)-1) return fail("SDL_RegisterEvents");

    app.window = SDL_CreateWindow("SDL2 event driven",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640, 480, SDL_WINDOW_RESIZABLE);
    if (!app.window) return fail("SDL_CreateWindow");
    defer { SDL_DestroyWindow(app.window); }

    app.renderer = SDL_CreateRenderer(app.window, -1, 0);
    if (!app.renderer) return fail("SDL_CreateRenderer");
    defer { SDL_DestroyRenderer(app.renderer); }

    SDL_TimerID timer = SDL_AddTimer(500, on_timer, (void *)(uintptr_t)app.tick_event);
    if (!timer) return fail("SDL_AddTimer");
    defer { SDL_RemoveTimer(timer); }

    return run(&app);
}