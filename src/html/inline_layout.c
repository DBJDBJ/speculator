#include "css/font_face.h"
#include "html/formatting.h"
#include "html/dom_node.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The font opened this much larger measures text to a fraction of a pixel; SDL_ttf itself
   only gives whole pixels. */
static constexpr int rulerScale = 16;

/* letters with spacing after each one, which SDL_ttf cannot do by itself. Each is drawn at
   its own fraction of a pixel, by sharing it out over two columns: rounded to whole pixels,
   narrow spacing would look uneven. */
static SDL_Surface *render_spaced(TTF_Font *font, TTF_Font *ruler, char *letters, SDL_Color fg,
                                 double spacing, double *advance)
{
    int width = 0, count = 0;
    TTF_SizeUTF8(ruler, letters, &width, nullptr);
    for (const char *at = letters; *at; at++)
        count += (*at & 0xC0) != 0x80; /* the other bytes only continue a letter */
    *advance = fmax((double)width / rulerScale + count * spacing, 0);

    int room = (int)ceil((double)width / rulerScale + fmax(count * spacing, 0)) + 1;
    SDL_Surface *whole = SDL_CreateRGBSurfaceWithFormat(0, room, TTF_FontHeight(font), 32, SDL_PIXELFORMAT_ARGB8888);
    if (!whole)
        return nullptr;
    const Uint32 clear = (Uint32)fg.r << 16 | (Uint32)fg.g << 8 | fg.b;
    SDL_FillRect(whole, nullptr, clear);

    int done = 0;
    for (char *from = letters, *to; *from; from = to, done++)
    {
        for (to = from + 1; (*to & 0xC0) == 0x80; to++)
            ;
        int before = 0;
        char kept = *from;
        *from = '\0';
        TTF_SizeUTF8(ruler, letters, &before, nullptr);
        *from = kept;

        kept = *to;
        *to = '\0';
        SDL_Surface *letter = TTF_RenderUTF8_Blended(font, from, fg);
        *to = kept;
        if (!letter)
            continue;

        double left = fmax((double)before / rulerScale + done * spacing, 0);
        int column = (int)left;
        double later = left - column; /* the part that falls in the next column */
        for (int y = 0; y < letter->h && y < whole->h; y++)
        {
            const Uint32 *in = (const Uint32 *)((const char *)letter->pixels + y * letter->pitch);
            Uint32 *out = (Uint32 *)((char *)whole->pixels + y * whole->pitch);
            for (int x = 0; x <= letter->w && column + x < whole->w; x++)
            {
                double alpha = (x < letter->w ? (in[x] >> 24) * (1 - later) : 0) +
                               (x > 0 ? (in[x - 1] >> 24) * later : 0) + (out[column + x] >> 24);
                out[column + x] = clear | (Uint32)fmin(lround(alpha), 255) << 24;
            }
        }
        SDL_FreeSurface(letter);
    }
    return whole;
}

/* The words of content, each rendered. A &nbsp; is part of its word, drawn as a space.
   ruler is only used, and only has to be there, when there is spacing between letters. */
static text_word *parse_text(size_t len, const char content[static len], TTF_Font *font, TTF_Font *ruler,
                       SDL_Color fg, double spacing)
{
    /* The space keeps its fraction of a pixel, which adds up along a line. */
    static const char spaces[] = "                                ";
    int width = 0, ascent = TTF_FontAscent(font);
    TTF_SetFontHinting(font, TTF_HINTING_LIGHT_SUBPIXEL);
    TTF_SizeUTF8(font, spaces, &width, nullptr);
    double space = (double)width / (sizeof(spaces) - 1) + spacing;
    TTF_SetFontHinting(font, TTF_HINTING_LIGHT); /* as Firefox: letters keep their widths */

    text_word *first = nullptr, **tail = &first;
    for (size_t i = 0; i < len;)
    {
        size_t start = i;
        while (i < len && isspace((unsigned char)content[i]))
            i++;
        bool spaced = i > start;
        start = i;
        while (i < len && !isspace((unsigned char)content[i]))
            i++;

        text_word *word = DBJ_CALLOC(1, sizeof(*word));
        char *letters = SDL_calloc(i - start + 1, 1);
        if (!word || !letters)
        {
            DBJ_FATAL_LOG("Out of memory: parse_text");
            exit(1);
        }
        size_t used = 0;
        for (size_t from = start; from < i; from++)
        {
            bool nbsp = from + 1 < i && !memcmp(content + from, "\u00A0", 2);
            letters[used++] = nbsp ? ' ' : content[from];
            from += nbsp;
        }
        word->content = letters;
        word->ascent = ascent;
        word->spaceBefore = spaced ? space : 0;
        if (used)
        {
            word->s = spacing != 0 ? render_spaced(font, ruler, letters, fg, spacing, &word->advance)
                                   : TTF_RenderUTF8_Blended(font, letters, fg);
            TTF_SizeUTF8(font, letters, &word->width, &word->height);
            if (word->s)
            {
                word->width = word->s->w;
                word->height = word->s->h;
            }
            if (spacing == 0)
                word->advance = word->width;
        }
        *tail = word;
        tail = &word->next;
    }
    return first;
}

void free_text(text_word *text)
{
    while (text)
    {
        text_word *next = text->next;
        SDL_FreeSurface(text->s);
        SDL_DestroyTexture(text->t);
        SDL_free(text->content);
        DBJ_FREE(text);
        text = next;
    }
}

void clear_layout_lines(layout_node *node)
{
    while (node->lines)
    {
        line_node *line = node->lines;
        node->lines = line->next;
        while (line->text)
        {
            positioned_word *word = line->text;
            line->text = word->next;
            DBJ_FREE(word);
        }
        DBJ_FREE(line);
    }
    node->lastLine = nullptr;
}

/* The font for a run of page text, scale times larger than its style says, closed by the
   caller. Call with the SDL_ttf lock held. */
static TTF_Font *open_page_font(const dom_node *tag, int scale)
{
    double weight = tag->style.fontweight.value;
    TTF_Font *font = nullptr;
    /* SDL_ttf takes whole points only. One point at this many dots per inch gives sizes such
       as 11.2 pixels too. */
    constexpr int point = 1;
    unsigned dpi = (unsigned)lround(CSSPX(tag, fontsize) * 72 * scale);
    if (!dpi)
        return nullptr;

    switch (tag->style.fontFamily.tag)
    {
    case FONT_DEFAULT:
        /* The same file chrome_font_path/chrome_font_bold were opened from (see
           init_renderer()): one fontconfig match per weight, not three bundled files, so
           only a regular/bold split -- no separate medium cut to pick between. */
        font = TTF_OpenFontDPI(weight < 600 ? chrome_font_path : chrome_font_bold_path, point, dpi, dpi);
        break;
    case FONT_UBUNTU:
    {
        /* One variable font file. Its named weights are chosen by the upper 16 bits of the
           face index: 3 is Regular, 4 Medium, 5 Bold. */
        long instance = weight < 450 ? 3 : weight < 600 ? 4 : 5;
        font = TTF_OpenFontIndexDPI("assets/Ubuntu/Ubuntu[wdth,wght].ttf", point, instance << 16, dpi, dpi);
        break;
    }
    case FONT_SYSTEM:
        /* Whatever weight this one file actually is: no per-weight files to pick between,
           unlike the two bundled fonts above -- a later step can ask TTF_SetFontStyle()
           for synthetic bold instead of ignoring weight outright. */
        font = TTF_OpenFontDPI(tag->style.fontFamily.systemFontPath, point, dpi, dpi);
        break;
    case FONT_FACE:
    {
        /* Opened fresh from the fetched bytes every time, same as the bundled files above --
           those bytes stay owned by the page's tab_t.fontFaces, so freesrc here only lets
           TTF_CloseFont() let go of the short-lived SDL_RWops wrapping them, not the bytes
           themselves. */
        const css_font_face *face = tag->style.fontFamily.face;
        SDL_RWops *stream = SDL_RWFromConstMem(face->bytes, (int)face->size);
        font = stream ? TTF_OpenFontDPIRW(stream, 1, point, dpi, dpi) : nullptr;
        break;
    }
    }
    return font;
}

[[nodiscard]] static text_look look_of(const dom_node *tag)
{
    return (text_look){.family = tag->style.fontFamily,
                      .weight = tag->style.fontweight.value,
                      .size = CSSPX(tag, fontsize),
                      .spacing = CSSPX(tag, letterSpacing),
                      .color = tag->style.color};
}

[[nodiscard]] static bool same_font_family(css_font_family was, css_font_family now)
{
    if (was.tag != now.tag)
        return false;
    switch (was.tag)
    {
    case FONT_DEFAULT:
    case FONT_UBUNTU:
        return true; /* nothing else varies between two uses of the same fixed font */
    case FONT_SYSTEM:
        return was.systemFontPath == now.systemFontPath;
    case FONT_FACE:
        return was.face == now.face;
    }
    return false;
}

void drop_stale_texts(dom_node *root)
{
    int depth = 0;
    for (dom_node *node = root; node; node = (dom_node *)dom_next(node, root, &depth))
    {
        if (node->kind != DOM_TEXT || !node->text.rendered)
            continue;
        text_look was = node->text.look, now = look_of(node);
        if (same_font_family(was.family, now.family) &&
            was.weight == now.weight && was.size == now.size && was.spacing == now.spacing &&
            was.color.r == now.color.r && was.color.g == now.color.g &&
            was.color.b == now.color.b && was.color.a == now.color.a)
            continue;
        free_text(node->text.rendered);
        node->text.rendered = nullptr;
    }
}

static void load_text(dom_node *tag)
{
    dbj_ttf_lock();
    defer { dbj_ttf_unlock(); }

    double spacing = CSSPX(tag, letterSpacing);
    TTF_Font *font = open_page_font(tag, 1);
    if (!font)
        return;
    defer { TTF_CloseFont(font); }
    TTF_Font *ruler = spacing != 0 ? open_page_font(tag, rulerScale) : nullptr;
    defer { if (ruler) TTF_CloseFont(ruler); }
    if (!ruler)
        spacing = 0;

    tag->text.look = look_of(tag);
    tag->text.rendered = parse_text(slice_len(tag->text.content), slice_ptr(tag->text.content),
                                   font, ruler, tag->style.color, spacing);
}

/* How far something reaches above and below the baseline of its line. */
typedef struct { double above, below; } extent_t;

/* text_word takes up its line-height, whatever the size of its letters: what is left over goes
   half above them and half below. */
[[nodiscard]] static extent_t text_extent(const dom_node *tag)
{
    /* From the font files, as parts of the font size. FONT_DEFAULT, FONT_SYSTEM and
       FONT_FACE borrow Noto Sans' own numbers as a placeholder: the real ones are not
       known until the matched or fetched file is actually opened -- reading them from it
       (TTF_FontAscent()/TTF_FontDescent()) is later work, not this step's; see
       fonts_solution.md. */
    static const struct { double ascent, descent, gap; } metrics[] = {
        [FONT_DEFAULT] = {1.05, 0.35, 0.1},
        [FONT_UBUNTU] = {0.932, 0.189, 0},
        [FONT_SYSTEM] = {1.05, 0.35, 0.1},
        [FONT_FACE] = {1.05, 0.35, 0.1}};

    css_font_family_tag family = tag->style.fontFamily.tag;
    double size = CSSPX(tag, fontsize);
    double ascent = round(metrics[family].ascent * size);
    double descent = round(metrics[family].descent * size);
    double normal = (metrics[family].ascent + metrics[family].descent + metrics[family].gap) * size;
    double height = CSS_NUMERIC(tag, lineheight) ? CSSPX(tag, lineheight)
                    : fmax(round(normal), ascent + descent);
    double above = ascent + (height - ascent - descent) / 2;
    return (extent_t){above, height - above};
}

/* The baseline of the last line of text in node, if it has one. */
[[nodiscard]] static bool last_baseline(const layout_node *node, double *baseline)
{
    if (node->lastLine)
        *baseline = node->lastLine->baseline;
    bool found = node->lastLine;
    if (node->type == LAYOUT_BOX)
        for (const layout_node *child = node->child; child; child = child->next)
            found |= last_baseline(child, baseline);
    return found;
}

/* An inline box without text, such as an image, stands on the baseline. */
[[nodiscard]] static extent_t box_extent(const layout_node *node)
{
    double height = node->layout.h, baseline;
    double above = last_baseline(node, &baseline) ? baseline - node->layout.y : height;
    return (extent_t){above + BOXPX(node, margintop), height - above + BOXPX(node, marginbottom)};
}

[[nodiscard]] static extent_t item_extent(const positioned_word *item)
{
    return item->node->type == LAYOUT_BOX ? box_extent(item->node) : text_extent(item->node->tag);
}

static positioned_word *add_item(positioned_word ***tail, layout_node *node, text_word *word)
{
    positioned_word *item = DBJ_CALLOC(1, sizeof(*item));
    if (!item)
    {
        DBJ_FATAL_LOG("Out of memory: add_item");
        exit(1);
    }
    item->node = node;
    item->word = word;
    **tail = item;
    *tail = &item->next;
    return item;
}

/* The triangle of a summary, as Firefox draws it: these are parts of the font size. */
static constexpr double markerSize = 0.46;    /* as wide as tall */
static constexpr double markerAdvance = 0.89; /* from its left side to the text */
static constexpr double markerRise = 0.08;    /* above the baseline */

/* Everything that goes on the lines of run, in order and measured, but not placed yet. */
static positioned_word *collect_items(layout_node *run)
{
    positioned_word *first = nullptr, **tail = &first;
    double space = 0; /* white space seen since the last item; more of it adds nothing */
    bool afterBox = false, afterMarker = false;

    for (layout_node *node = run->child; node; node = node->next)
    {
        switch (node->type)
        {
        case LAYOUT_TEXT:
            if (!node->tag->text.rendered)
                load_text(node->tag);
            for (text_word *word = node->tag->text.rendered; word; word = word->next)
            {
                if (space == 0 && !afterMarker)
                    space = word->spaceBefore;
                if (!word->content[0])
                    continue;
                positioned_word *item = add_item(&tail, node, word);
                item->layout.w = word->advance;
                item->layout.h = word->height;
                item->spaceBefore = space;
                item->breakBefore = space > 0 || afterBox;
                space = 0;
                afterBox = afterMarker = false;
            }
            break;
        case LAYOUT_BOX:
        {
            layout_inline_box(node);
            positioned_word *item = add_item(&tail, node, nullptr);
            item->layout.w = node->layout.w + BOXPX(node, marginleft) + BOXPX(node, marginright);
            item->layout.h = node->layout.h;
            item->spaceBefore = space;
            item->breakBefore = true;
            space = 0;
            afterBox = true;
            afterMarker = false;
            break;
        }
        case LAYOUT_BREAK:
            add_item(&tail, node, nullptr);
            space = 0;
            afterBox = false;
            break;
        case LAYOUT_MARKER: /* always first; it brings its own space */
        {
            positioned_word *item = add_item(&tail, node, nullptr);
            item->layout.w = markerAdvance * CSSPX(node->tag, fontsize);
            item->layout.h = markerSize * CSSPX(node->tag, fontsize);
            afterMarker = true;
            break;
        }
        case LAYOUT_RUN: /* never inside another run */
            break;
        }
    }
    return first;
}

static line_node *add_line(layout_node *run)
{
    line_node *line = DBJ_CALLOC(1, sizeof(*line));
    if (!line)
    {
        DBJ_FATAL_LOG("Out of memory: add_line");
        exit(1);
    }
    if (run->lastLine)
        run->lastLine->next = line;
    else
        run->lines = line;
    run->lastLine = line;
    return line;
}

/* Lines up everything on line along one baseline. The line is at least as tall as text of
   the element around it. Returns its height. */
static double align_line(const layout_node *run, line_node *line, double top)
{
    extent_t tallest = text_extent(run->parent->tag);
    for (const positioned_word *item = line->text; item; item = item->next)
    {
        extent_t extent = item_extent(item);
        tallest.above = fmax(tallest.above, extent.above);
        tallest.below = fmax(tallest.below, extent.below);
    }

    line->baseline = top + tallest.above;
    for (positioned_word *item = line->text; item; item = item->next)
    {
        layout_node *node = item->node;
        if (item->word)
            item->layout.y = round(line->baseline) - item->word->ascent;
        else if (node->type == LAYOUT_MARKER)
            item->layout.y = round(line->baseline) - markerRise * CSSPX(node->tag, fontsize) - item->layout.h;
        else if (node->type == LAYOUT_BOX)
        {
            item->layout.y = line->baseline - box_extent(node).above + BOXPX(node, margintop);
            move_layout(node, item->layout.x + BOXPX(node, marginleft) - node->layout.x,
                       item->layout.y - node->layout.y);
        }
    }
    return tallest.above + tallest.below;
}

double ifc_layout(layout_node *run, double available)
{
    double widest = 0;
    line_node *line = nullptr;

    clear_layout_lines(run);
    for (positioned_word *item = collect_items(run), *rest; item; item = rest)
    {
        /* From here up to the next place where the line may break. */
        positioned_word *last = item;
        double width = item->layout.w;
        while (last->node->type != LAYOUT_BREAK && last->next && !last->next->breakBefore)
        {
            last = last->next;
            width += last->layout.w;
        }
        rest = last->next;
        last->next = nullptr;

        if (line && line->text && line->width + item->spaceBefore + width > available + 0.01)
            line = nullptr;
        if (!line)
            line = add_line(run);

        if (line->text)
        {
            line->width += item->spaceBefore;
            line->lastWord->next = item;
        }
        else
            line->text = item;
        line->lastWord = last;
        for (positioned_word *placed = item; placed; placed = placed->next)
        {
            placed->layout.x = run->layout.x + line->width;
            line->width += placed->layout.w;
        }
        widest = fmax(widest, line->width);
        if (last->node->type == LAYOUT_BREAK)
            line = nullptr;
    }

    run->layout.h = 0;
    for (line = run->lines; line; line = line->next)
        run->layout.h += align_line(run, line, run->layout.y + run->layout.h);
    return widest;
}
