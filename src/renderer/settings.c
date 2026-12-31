#include "renderer/renderer.h"
#include "renderer/chrome.h"

image_elms settingsIcons = {
    .src1 = "assets/icons/add.png",
    .src2 = "assets/icons/history.png",
    .src3 = "assets/icons/github.png",
    .src4 = "assets/icons/debug.png",
    .src5 = "assets/icons/help.png",
    .src6 = "assets/icons/settings2.png",
    .src7 = "assets/icons/x.png",
    .src8 = "assets/icons/exit.png",
    .t1 = nullptr,
    .t2 = nullptr,
    .t3 = nullptr,
    .t4 = nullptr,
    .t5 = nullptr,
    .t6 = nullptr,
    .r1 = false,
    .r2 = false,
    .r3 = false,
    .r4 = false,
    .r5 = false,
    .r6 = false};

image_elms settingsText = {
    .src1 = "New Tab",
    .src2 = "History",
    .src3 = "Github",
    .src4 = "Debug",
    .src5 = "Help",
    .src6 = "Settings",
    .src7 = "Empty Cache",
    .src8 = "Exit",
    .t1 = nullptr,
    .t2 = nullptr,
    .t3 = nullptr,
    .t4 = nullptr,
    .t5 = nullptr,
    .t6 = nullptr,
    .r1 = false,
    .r2 = false,
    .r3 = false,
    .r4 = false,
    .r5 = false,
    .r6 = false};

bool SHOW_SETTINGS_MENU = false;
int hoveredSettingsRow = -1;

#define SETTINGS_MENU_ROWS 8
#define SETTINGS_MENU_WIDTH 300

int settings_row_height(void)
{
    if (!settingsText.t1)
        return 0;
    int h;
    if (SDL_QueryTexture(settingsText.t1, nullptr, nullptr, nullptr, &h) < 0)
        return 0;
    return h + 4 * BORDER_PADDING;
}

SDL_Rect settings_menu_rect(void)
{
    int height = settings_row_height();
    return (SDL_Rect){5, BORDER_HEIGHT + 5, SETTINGS_MENU_WIDTH, SETTINGS_MENU_ROWS * height};
}

void render_setting(void)
{
    if (!SHOW_SETTINGS_MENU)
        return;

    SDL_Renderer *renderer = renderer_instance()->renderer;

    if (!settingsIcons.t1)
        init_image_elms(&settingsIcons);
    if (!settingsText.t1)
        init_text_elms(&settingsText, chrome_font_regular, (SDL_Color){230, 230, 230});
    int w, h;
    if (SDL_QueryTexture(settingsText.t1, nullptr, nullptr, &w, &h) < 0)
        return;

    int height = h + 4 * BORDER_PADDING;
    int settingWidth = SETTINGS_MENU_WIDTH;
    SDL_Rect r = {
        5,
        BORDER_HEIGHT + 5,
        settingWidth,
        SETTINGS_MENU_ROWS * height};

    SDL_SetRenderDrawColor(renderer, MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);

    roundedBoxRGBA(renderer,
                   r.x,
                   r.y,
                   r.x + r.w,
                   r.y + r.h,
                   10,
                   MAIN_COLOR.r, MAIN_COLOR.g, MAIN_COLOR.b, MAIN_COLOR.a);

    roundedRectangleRGBA(renderer,
                         r.x,
                         r.y,
                         r.x + r.w,
                         r.y + r.h,
                         10,
                         ACCENT_COLOR.r, ACCENT_COLOR.g, ACCENT_COLOR.b, ACCENT_COLOR.a);

    int iw, ih;
    if (SDL_QueryTexture(settingsIcons.t2, nullptr, nullptr, &iw, &ih) < 0 || ih == 0)
        return;

    iw = ((iw + 0.0) / ih) * (h - 1.5 * BORDER_PADDING);
    ih = h - 1.5 * BORDER_PADDING;

    SDL_Rect ir = {
        r.x + BORDER_PADDING * 2,
        r.y + height / 2 - ih / 2,
        iw,
        ih};

    SDL_Rect tr = {
        r.x + 2 * 2 * BORDER_PADDING + iw,
        r.y + height / 2 - h / 2,
        w,
        h};

    SDL_Texture *icons[] = {
        settingsIcons.t1, settingsIcons.t2, settingsIcons.t3, settingsIcons.t4,
        settingsIcons.t5, settingsIcons.t6, settingsIcons.t7, settingsIcons.t8
    };
    SDL_Texture *labels[] = {
        settingsText.t1, settingsText.t2, settingsText.t3, settingsText.t4,
        settingsText.t5, settingsText.t6, settingsText.t7, settingsText.t8
    };
    for (size_t row = 0; row < sizeof(icons) / sizeof(*icons); row++)
    {
        if ((int)row == hoveredSettingsRow)
        {
            SDL_SetRenderDrawColor(renderer, 71, 71, 71, 255);
            SDL_Rect rowRect = {r.x + 2, r.y + (int)row * height, r.w - 4, height};
            SDL_RenderFillRect(renderer, &rowRect);
        }
        SDL_QueryTexture(labels[row], nullptr, nullptr, &tr.w, nullptr);
        SDL_RenderCopy(renderer, icons[row], nullptr, &ir);
        SDL_RenderCopy(renderer, labels[row], nullptr, &tr);
        ir.y += height;
        tr.y += height;
    }
}
