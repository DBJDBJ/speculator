#include "renderer/renderer.h"
#include "renderer/chrome.h"
#include "browser/events.h"
#include "browser/searchbar.h"
#include "css/system_fonts.h"
#include <dbj_log.h>

#include <dbj_alloc.h>

#include <pthread.h>

renderer_t *renderer_instance(void)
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
    static renderer_t instance;
    return &instance;
}

static pthread_mutex_t g_ttf_mutex = PTHREAD_MUTEX_INITIALIZER;

void dbj_ttf_lock(void)
{
    pthread_mutex_lock(&g_ttf_mutex);
}

void dbj_ttf_unlock(void)
{
    pthread_mutex_unlock(&g_ttf_mutex);
}

_Atomic int WINDOW_W = 1200;
_Atomic int WINDOW_H = 850;

int BORDER_HEIGHT = 45;
int BORDER_PADDING = 5;
int BORDER_ICON_H = 15;
int TAB_WIDTH = 250;
int FAVICON_WIDTH = 20;
int MENU_BUTTON_WIDTH = 35;

TTF_Font *chrome_font_regular = nullptr;
TTF_Font *chrome_font_bold = nullptr;
char chrome_font_path[256] = {0};
char chrome_font_bold_path[256] = {0};

SDL_Color tab_fg = {214, 214, 214};

const SDL_Color MAIN_COLOR = {15, 14, 13, 255};
const SDL_Color ACCENT_COLOR = {88, 90, 96, 255};

void update_window_size(void)
{
    SDL_Window *window = renderer_instance()->window;
    int width, height;
    SDL_GetWindowSize(window, &width, &height);
    WINDOW_W = width;
    WINDOW_H = height;
}

bool init_renderer(void)
{
    renderer_t *display = renderer_instance();
    search_bar_t *search_bar = search_bar_instance();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "2");   // best filtering for scaled textures
    SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED, "0"); // allow native backing pixels
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");

    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER); /* TIMER: the event-driven loop's own
        animation ticks, architecture/feasible/application/application_structure/application_structure.md */
    IMG_Init(IMG_INIT_PNG);
    dbj_ttf_lock();
    TTF_Init();
    dbj_ttf_unlock();

    // Open on whichever display currently has the mouse cursor, not always
    // the primary display, and not maximized/fullscreen.
    int displayIndex = 0;
    int mouseX, mouseY;
    SDL_GetGlobalMouseState(&mouseX, &mouseY);
    for (int i = 0; i < SDL_GetNumVideoDisplays(); i++)
    {
        SDL_Rect bounds;
        if (SDL_GetDisplayBounds(i, &bounds) == 0 && SDL_PointInRect(&(SDL_Point){mouseX, mouseY}, &bounds))
        {
            displayIndex = i;
            break;
        }
    }

    display->window = SDL_CreateWindow("Speculator", SDL_WINDOWPOS_CENTERED_DISPLAY(displayIndex), SDL_WINDOWPOS_CENTERED_DISPLAY(displayIndex), WINDOW_W, WINDOW_H, SDL_WINDOW_RESIZABLE);
    display->renderer = SDL_CreateRenderer(display->window, -1, SDL_RENDERER_ACCELERATED);

    SDL_Window *window = display->window;
    SDL_Renderer *renderer = display->renderer;

    if (!window || !renderer)
        return false;

    SDL_Surface *iconSurface = assets_image_surface(ASSET_IMAGE_SPLASH_TRANSPARENT);
    if (iconSurface)
    {
        SDL_SetWindowIcon(window, iconSurface);
        SDL_FreeSurface(iconSurface);
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    const char *regularFile = system_default_font_path(false, chrome_font_path, sizeof chrome_font_path);
    const char *boldFile = system_default_font_path(true, chrome_font_bold_path, sizeof chrome_font_bold_path);

    dbj_ttf_lock();
    chrome_font_regular = regularFile ? TTF_OpenFont(regularFile, BORDER_ICON_H + 1) : nullptr;
    chrome_font_bold = boldFile ? TTF_OpenFont(boldFile, BORDER_ICON_H + 5) : nullptr;
    dbj_ttf_unlock();

    if (!chrome_font_regular || !chrome_font_bold)
        return false;

    SDL_Color color = {140, 140, 140};
    dbj_ttf_lock();
    SDL_Surface *searchSurface = TTF_RenderUTF8_Blended(chrome_font_regular, search_bar->defaultText, color);
    dbj_ttf_unlock();
    if (!searchSurface)
        return false;
    search_bar->t1 = SDL_CreateTextureFromSurface(renderer, searchSurface);
    search_bar->dtw = searchSurface->w;
    search_bar->dth = searchSurface->h;
    SDL_FreeSurface(searchSurface);
    search_bar->text = DBJ_CALLOC(1, 1);
    search_bar->tw = 0;
    search_bar->th = BORDER_ICON_H + 5;
    return search_bar->text != nullptr;
}

void shutdown_renderer(void)
{
    renderer_t *display = renderer_instance();
    search_bar_t *search_bar = search_bar_instance();

    DBJ_FREE(search_bar->text);
    dbj_ttf_lock();
    if (chrome_font_regular)
        TTF_CloseFont(chrome_font_regular);
    if (chrome_font_bold)
        TTF_CloseFont(chrome_font_bold);
    dbj_ttf_unlock();

    SDL_DestroyRenderer(display->renderer);
    SDL_DestroyWindow(display->window);
    display->renderer = nullptr;
    display->window = nullptr;
    dbj_ttf_lock();
    TTF_Quit();
    dbj_ttf_unlock();
    IMG_Quit();
    SDL_Quit();
}

void init_text_elms(image_elms *elements, TTF_Font *font, SDL_Color fg)
{
    SDL_Renderer *renderer = renderer_instance()->renderer;

    struct
    {
        const char *source;
        SDL_Texture **texture;
    } entries[] = {
        {elements->src1, &elements->t1}, {elements->src2, &elements->t2},
        {elements->src3, &elements->t3}, {elements->src4, &elements->t4},
        {elements->src5, &elements->t5}, {elements->src6, &elements->t6},
        {elements->src7, &elements->t7}, {elements->src8, &elements->t8},
        {elements->src9, &elements->t9}, {elements->src10, &elements->t10}
    };

    for (size_t i = 0; i < sizeof(entries) / sizeof(*entries); i++)
    {
        const char *source = entries[i].source;
        if (!*source || *entries[i].texture)
            continue;

        dbj_ttf_lock();
        SDL_Surface *surface = TTF_RenderUTF8_Blended(font, source, fg);
        dbj_ttf_unlock();
        if (surface)
        {
            *entries[i].texture = SDL_CreateTextureFromSurface(renderer, surface);
            SDL_FreeSurface(surface);
        }
    }
}

void init_icon_elms(icon_elms *elements)
{
    SDL_Texture **slots[] = {
        &elements->t1, &elements->t2, &elements->t3, &elements->t4, &elements->t5,
        &elements->t6, &elements->t7, &elements->t8, &elements->t9, &elements->t10
    };
    const asset_image_id_t ids[] = {
        elements->id1, elements->id2, elements->id3, elements->id4, elements->id5,
        elements->id6, elements->id7, elements->id8, elements->id9, elements->id10
    };

    for (size_t i = 0; i < sizeof(ids) / sizeof(*ids); i++)
    {
        if (ids[i] == ASSET_IMAGE_NONE || *slots[i])
            continue;
        *slots[i] = assets_image_texture(ids[i]);
    }
}
