#include "renderer/page_view_tool.h"
#include "renderer/renderer.h"
#include "browser/page.h"
#include "browser/wake.h"
#include <dbj_log.h>
#include <dbj_defer.h>

#include <SDL2/SDL_image.h>

#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

[[nodiscard]] page_view_tool_t *page_view_tool_instance(void)
{
#if DBJ_DEBUG_BUILD
    static pthread_t mainThread;
    static bool mainThreadSet = false;
    if (!mainThreadSet)
    {
        mainThread = pthread_self();
        mainThreadSet = true;
    }
    else if (!pthread_equal(pthread_self(), mainThread))
        DBJ_FATAL_LOG("%s: wrong thread", __func__);
#endif

    static page_view_tool_t instance = {.scale = 1.0};
    return &instance;
}

/* The largest n in 1..14 columns whose scale (never above 1) is also the largest -- more
   columns make each one narrower but its page-height slice shorter, so the best n is not
   always the most columns; trying all 14 is cheap, once per Page View paint. */
[[nodiscard]] static int best_column_count(double pageWidth, double pageHeight, int viewHeight, double *scaleOut)
{
    int best = 1;
    double bestScale = 0;
    for (int n = 1; n <= 14; n++)
    {
        double widthFit = (double)WINDOW_W / (n * pageWidth);
        double heightFit = (double)viewHeight / (pageHeight / n);
        double fit = fmin(widthFit, heightFit);
        if (fit > 1.0)
            fit = 1.0;
        if (fit > bestScale)
        {
            bestScale = fit;
            best = n;
        }
    }
    *scaleOut = bestScale;
    return best;
}

void page_view_toggle(page_t *page)
{
    page_view_tool_t *tool = page_view_tool_instance();
    tool->active = !tool->active;
    if (page)
        page->scrollY = 0;

    if (!tool->active)
    {
        show_status_notice("Page View: off", false);
        return;
    }

    char message[160] = "Page View: whole page, columns scaled to fit -- screenshot it yourself";
    if (page && page->MAXHEIGHT > 0 && page->fittedWidth > 0)
    {
        int viewHeight = WINDOW_H - 2 * BORDER_HEIGHT;
        double scale;
        int columns = best_column_count((double)page->fittedWidth, (double)page->MAXHEIGHT, viewHeight, &scale);
        snprintf(message, sizeof message, "Page View: %d column%s, scale %.2f -- screenshot it yourself", columns,
                 columns == 1 ? "" : "s", scale);
    }
    show_status_notice(message, false);
}

void page_view_paint(page_t *page)
{
    page_view_tool_t *tool = page_view_tool_instance();

    if (!tool->active || page->MAXHEIGHT <= 0 || page->fittedWidth <= 0)
    {
        tool->scale = 1.0;
        page->render(page->LAYOUT, page);
        page->draw_scrollbar(page);
        return;
    }

    int viewHeight = WINDOW_H - 2 * BORDER_HEIGHT;
    double scale;
    int columns = best_column_count((double)page->fittedWidth, (double)page->MAXHEIGHT, viewHeight, &scale);

    SDL_Renderer *renderer = renderer_instance()->renderer;
    SDL_Rect previousViewport;
    SDL_RenderGetViewport(renderer, &previousViewport);
    float previousScaleX, previousScaleY;
    SDL_RenderGetScale(renderer, &previousScaleX, &previousScaleY);
    int previousScrollY = page->scrollY;

    /* Columns rarely fill the window exactly -- scale is picked to fit each slice's height
       as much as its width, so there is near-always leftover room somewhere (short of the
       window's full width, or below a shorter last column). render_page_background() already
       painted the page's own background there in plain white; a flat gray instead reads as
       "empty margin," not "still loading" or "nothing rendered here." */
    SDL_Rect pageArea = {0, 2 * BORDER_HEIGHT, WINDOW_W, WINDOW_H - 2 * BORDER_HEIGHT};
    SDL_SetRenderDrawColor(renderer, 170, 170, 170, 255);
    SDL_RenderFillRect(renderer, &pageArea);

    tool->scale = scale;
    int columnWidth = WINDOW_W / columns;
    /* page->render()/draw_scrollbar() add 2*BORDER_HEIGHT to every y they draw at (see
       src/renderer/layout.c), so the viewport is shifted up by that same offset, scaled down,
       to keep a column's top aligned with the chrome's bottom edge instead of sliding under it. */
    int viewportY = (int)lround(2 * BORDER_HEIGHT * (1.0 - scale));
    double sliceHeight = (double)page->MAXHEIGHT / columns;

    for (int col = 0; col < columns; col++)
    {
        int columnX = col * columnWidth;
        int thisColumnWidth = col == columns - 1 ? WINDOW_W - columnX : columnWidth; /* last one takes any remainder */
        SDL_Rect columnViewport = {columnX, viewportY, thisColumnWidth, WINDOW_H - viewportY};
        /* SDL_RenderSetViewport() multiplies the rect it is given by whatever scale is
           already in effect -- columnViewport is in real device pixels, so scale must be
           back at identity before setting it, or every column after the first inherits the
           previous one's scale and gets a squashed, wrongly placed viewport. */
        SDL_RenderSetScale(renderer, 1.0f, 1.0f);
        SDL_RenderSetViewport(renderer, &columnViewport);
        SDL_RenderSetScale(renderer, (float)scale, (float)scale);
        /* render_page()'s one call to this, before page_view_paint(), happens at full scale
           over the whole window; the gray margin fill above then paints straight over it.
           Call it again here, per column, now that this column's own viewport/scale are set,
           so a page with no background of its own on text still shows its real background,
           not the gray margin color, behind its columns. */
        page->render_background(page);
        page->scrollY = (int)lround(col * sliceHeight);
        page->render(page->LAYOUT, page);
    }

    /* The last column's node walk may have set these from wherever the real mouse happens to
       sit on screen -- meaningless in column-scaled coordinates, but events.c's click handler
       does not know that and would follow it as an ordinary link. */
    page->hoveredLink = nullptr;
    page->hoveredDetails = nullptr;

    tool->scale = 1.0;
    page->scrollY = previousScrollY;
    SDL_RenderSetScale(renderer, previousScaleX, previousScaleY);
    SDL_RenderSetViewport(renderer, &previousViewport);
}

typedef struct
{
    SDL_Surface *captured;
    page_view_tool_t *tool; /* the single instance's address, taken on the main thread by
                                page_view_save_as() -- page_view_tool_instance() itself must
                                not be called from this thread, it is checked against the
                                main thread only, in debug builds (see this header's doc
                                comment); same reasoning rules out show_status_notice() here,
                                status_bar_instance() carries the identical guard. */
} save_job;

/* One save at a time is all this ever needs -- a static slot, not a heap allocation, guarded
   by page_view_tool_t.saving so a second click while one is in flight cannot overwrite it. */
static save_job theSaveJob;

/* Runs entirely off the main thread: the native save dialog (zenity, blocking, sometimes for
   as long as DBJ takes to pick a name) and the PNG write. Leaves its result on *job->tool for
   page_view_tool_poll() to turn into a status notice, back on the main thread. */
static int save_worker(void *arg)
{
    save_job *job = arg;
    SDL_Surface *captured = job->captured;
    page_view_tool_t *tool = job->tool;
    defer { atomic_store(&tool->saving, false); }

    /* No file-save dialog of our own anywhere in this codebase -- zenity gives a native one
       cheaply, already present on DBJ's desktop. Starts in Downloads, where he looks for
       anything he just saved; zenity still lets him go anywhere else or rename it.
       pclose()'s exit status, not just a nullptr FILE*, is what actually tells a cancel
       (empty/no stdout) apart from zenity itself missing. */
    FILE *dialog = popen("zenity --file-selection --save --confirm-overwrite "
                         "--title='Save Page View As' --filename=\"$HOME/Downloads/Page View.png\" "
                         "--file-filter='PNG | *.png' 2>/dev/null",
                         "r");
    char path[PATH_MAX] = {0};
    bool gotPath = dialog && fgets(path, sizeof path, dialog) != nullptr;
    int dialogStatus = dialog ? pclose(dialog) : -1;
    if (gotPath)
        path[strcspn(path, "\n")] = '\0';

    if (!dialog || dialogStatus != 0 || !gotPath || !path[0])
        snprintf(tool->saveResultMessage, sizeof tool->saveResultMessage, "Save Page View As: canceled");
    else if (IMG_SavePNG(captured, path) != 0)
    {
        DBJ_WARN_LOG("page_view_save_as: IMG_SavePNG('%s') failed: %s", path, IMG_GetError());
        snprintf(tool->saveResultMessage, sizeof tool->saveResultMessage, "Save Page View As: could not write the file");
        tool->saveResultWarning = true;
    }
    else
        snprintf(tool->saveResultMessage, sizeof tool->saveResultMessage, "Page View saved to %.200s", path);

    SDL_FreeSurface(captured);
    atomic_store(&tool->saveResultReady, true);
    wake_post(); /* the main loop may be asleep in SDL_WaitEvent -- wake it to notice */
    return 0;
}

/* How much larger than the window the saved picture is -- CLAUDE, judging fixes from it:
   "At 1200 x 760 I cannot read any text." Same column layout, just as if the window were
   this many times bigger, so the text in it is this many times more legible. */
constexpr int saveSizeMultiplier = 3;

void page_view_save_as(page_t *page)
{
    page_view_tool_t *tool = page_view_tool_instance();
    if (!page || !tool->active)
        return;

    if (atomic_load(&tool->saving))
    {
        show_status_notice("Save Page View As: already saving", true);
        return;
    }

    SDL_Renderer *renderer = renderer_instance()->renderer;
    if (!SDL_RenderTargetSupported(renderer))
    {
        show_status_notice("Save Page View As: not supported here", true);
        return;
    }

    int previousWindowW = WINDOW_W, previousWindowH = WINDOW_H;
    int targetW = previousWindowW * saveSizeMultiplier, targetH = previousWindowH * saveSizeMultiplier;
    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, targetW, targetH);
    if (!target)
    {
        DBJ_WARN_LOG("page_view_save_as: SDL_CreateTexture failed: %s", SDL_GetError());
        show_status_notice("Save Page View As: could not start", true);
        return;
    }
    SDL_Texture *previousTarget = SDL_GetRenderTarget(renderer);
    SDL_SetRenderTarget(renderer, target);

    /* best_column_count() below, and render_layout()/render_inline_lines()'s own scale-aware
       cull checks (src/renderer/layout.c), all read WINDOW_W/WINDOW_H directly -- set to the
       offscreen target's own size for exactly this paint, so the same column layout comes
       out saveSizeMultiplier times as large, then restored before anything else can see it.
       This runs synchronously on the main thread with nothing else touching these in
       between, same as the rest of this function always has. */
    WINDOW_W = targetW;
    WINDOW_H = targetH;

    /* A clean repaint of just the columns, no chrome or context menu over it -- those are
       what is actually on screen right now, since this runs from the menu's own row. Reading
       the pixels back, like the repaint itself, must happen here, on the main/render thread. */
    page->render_background(page);
    page_view_paint(page);

    SDL_Rect pageArea = {0, 2 * BORDER_HEIGHT, WINDOW_W, WINDOW_H - 2 * BORDER_HEIGHT};
    SDL_Surface *captured = SDL_CreateRGBSurfaceWithFormat(0, pageArea.w, pageArea.h, 32, SDL_PIXELFORMAT_ARGB8888);
    bool readOk = captured && SDL_RenderReadPixels(renderer, &pageArea, SDL_PIXELFORMAT_ARGB8888, captured->pixels,
                                                    captured->pitch) == 0;

    WINDOW_W = previousWindowW;
    WINDOW_H = previousWindowH;
    SDL_SetRenderTarget(renderer, previousTarget);
    SDL_DestroyTexture(target);

    if (!captured)
    {
        /* Not necessarily OOM -- SDL_GetError() has the real reason, which could just as
           easily be a degenerate pageArea (a tiny window) or an unsupported format; either
           way it is no worse than SDL_RenderReadPixels failing below, so it is handled the
           same way: a status notice, not taking the whole browser down over a screenshot. */
        DBJ_WARN_LOG("page_view_save_as: SDL_CreateRGBSurfaceWithFormat failed: %s", SDL_GetError());
        show_status_notice("Save Page View As: could not start", true);
        return;
    }
    if (!readOk)
    {
        DBJ_WARN_LOG("page_view_save_as: SDL_RenderReadPixels failed: %s", SDL_GetError());
        show_status_notice("Save Page View As: could not read the screen", true);
        SDL_FreeSurface(captured);
        return;
    }

    tool->saveResultWarning = false;
    theSaveJob = (save_job){.captured = captured, .tool = tool};
    atomic_store(&tool->saving, true);
    SDL_Thread *thread = SDL_CreateThread(save_worker, "page_view_save", &theSaveJob);
    if (!thread)
    {
        DBJ_WARN_LOG("page_view_save_as: SDL_CreateThread failed: %s", SDL_GetError());
        show_status_notice("Save Page View As: could not start", true);
        atomic_store(&tool->saving, false);
        SDL_FreeSurface(captured);
        return;
    }
    SDL_DetachThread(thread); /* fire-and-forget: its result comes back through saveResultReady */
}

void page_view_tool_poll(void)
{
    page_view_tool_t *tool = page_view_tool_instance();
    if (!atomic_load(&tool->saveResultReady))
        return;
    show_status_notice(tool->saveResultMessage, tool->saveResultWarning);
    atomic_store(&tool->saveResultReady, false);
}

void page_view_reset(void)
{
    page_view_tool_instance()->active = false;
}
