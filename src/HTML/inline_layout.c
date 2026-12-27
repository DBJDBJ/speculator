#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "renderer/renderer.h"
#include "utils/dbj_browser_log.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The words of content, each rendered. A &nbsp; is part of its word, drawn as a space. */
static Text *parseText(size_t len, const char content[static len], TTF_Font *font, SDL_Color fg)
{
    /* The space keeps its fraction of a pixel, which adds up along a line. */
    static const char spaces[] = "                                ";
    int width = 0, ascent = TTF_FontAscent(font);
    TTF_SetFontHinting(font, TTF_HINTING_LIGHT_SUBPIXEL);
    TTF_SizeUTF8(font, spaces, &width, nullptr);
    double space = (double)width / (sizeof(spaces) - 1);
    TTF_SetFontHinting(font, TTF_HINTING_LIGHT); /* as Firefox: letters keep their widths */

    Text *first = nullptr, **tail = &first;
    for (size_t i = 0; i < len;)
    {
        size_t start = i;
        while (i < len && isspace((unsigned char)content[i]))
            i++;
        bool spaced = i > start;
        start = i;
        while (i < len && !isspace((unsigned char)content[i]))
            i++;

        Text *word = DBJ_CALLOC(1, sizeof(*word));
        char *letters = SDL_calloc(i - start + 1, 1);
        if (!word || !letters)
        {
            DBJ_FATAL_LOG("Out of memory: parseText");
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
            word->s = TTF_RenderUTF8_Blended(font, letters, fg);
            TTF_SizeUTF8(font, letters, &word->width, &word->height);
            if (word->s)
            {
                word->width = word->s->w;
                word->height = word->s->h;
            }
        }
        *tail = word;
        tail = &word->next;
    }
    return first;
}

void freeText(Text *text)
{
    while (text)
    {
        Text *next = text->next;
        SDL_FreeSurface(text->s);
        SDL_DestroyTexture(text->t);
        SDL_free(text->content);
        DBJ_FREE(text);
        text = next;
    }
}

void clearLayoutLines(LayoutNode *node)
{
    while (node->lines)
    {
        LineNode *line = node->lines;
        node->lines = line->next;
        while (line->text)
        {
            PositionedWord *word = line->text;
            line->text = word->next;
            DBJ_FREE(word);
        }
        DBJ_FREE(line);
    }
    node->lastLine = nullptr;
}

/* The font for a run of page text, closed by the caller. Call with the SDL_ttf lock held. */
static TTF_Font *openPageFont(const dom_node *tag)
{
    double weight = tag->style.fontweight.value;
    int size = (int)lround(CSSPX(tag, fontsize));
    TTF_Font *font = nullptr;

    switch (tag->style.fontFamily)
    {
    case FONT_POPPINS:
        font = TTF_OpenFont(weight < 450   ? "assets/Poppins/Poppins-Regular.ttf"
                            : weight < 600 ? "assets/Poppins/Poppins-Medium.ttf"
                                           : "assets/Poppins/Poppins-Bold.ttf", size);
        break;
    case FONT_UBUNTU:
    {
        /* One variable font file. Its named weights are chosen by the upper 16 bits of the
           face index: 3 is Regular, 4 Medium, 5 Bold. */
        long instance = weight < 450 ? 3 : weight < 600 ? 4 : 5;
        font = TTF_OpenFontIndex("assets/Ubuntu/Ubuntu[wdth,wght].ttf", size, instance << 16);
        break;
    }
    }
    return font;
}

static void loadText(dom_node *tag)
{
    dbj_ttf_lock();
    defer { dbj_ttf_unlock(); }

    TTF_Font *font = openPageFont(tag);
    if (!font)
        return;
    defer { TTF_CloseFont(font); }

    tag->text.rendered = parseText(slice_len(tag->text.content), slice_ptr(tag->text.content),
                                   font, tag->style.color);
}

/* How far something reaches above and below the baseline of its line. */
typedef struct { double above, below; } Extent;

/* Text takes up its line-height, whatever the size of its letters: what is left over goes
   half above them and half below. */
static Extent textExtent(const dom_node *tag)
{
    /* From the font files, as parts of the font size. */
    static const struct { double ascent, descent, gap; } metrics[] = {
        [FONT_POPPINS] = {1.05, 0.35, 0.1},
        [FONT_UBUNTU] = {0.932, 0.189, 0}};

    double size = CSSPX(tag, fontsize);
    double ascent = round(metrics[tag->style.fontFamily].ascent * size);
    double descent = round(metrics[tag->style.fontFamily].descent * size);
    double normal = (metrics[tag->style.fontFamily].ascent + metrics[tag->style.fontFamily].descent +
                     metrics[tag->style.fontFamily].gap) * size;
    double height = CSS_NUMERIC(tag, lineheight) ? CSSPX(tag, lineheight)
                    : fmax(round(normal), ascent + descent);
    double above = ascent + (height - ascent - descent) / 2;
    return (Extent){above, height - above};
}

/* The baseline of the last line of text in node, if it has one. */
static bool lastBaseline(const LayoutNode *node, double *baseline)
{
    if (node->lastLine)
        *baseline = node->lastLine->baseline;
    bool found = node->lastLine;
    if (node->type == LAYOUT_BOX)
        for (const LayoutNode *child = node->child; child; child = child->next)
            found |= lastBaseline(child, baseline);
    return found;
}

/* An inline box without text, such as an image, stands on the baseline. */
static Extent boxExtent(const LayoutNode *node)
{
    double height = node->layout.h, baseline;
    double above = lastBaseline(node, &baseline) ? baseline - node->layout.y : height;
    return (Extent){above + BOXPX(node, margintop), height - above + BOXPX(node, marginbottom)};
}

static Extent itemExtent(const PositionedWord *item)
{
    return item->node->type == LAYOUT_BOX ? boxExtent(item->node) : textExtent(item->node->tag);
}

static PositionedWord *addItem(PositionedWord ***tail, LayoutNode *node, Text *word)
{
    PositionedWord *item = DBJ_CALLOC(1, sizeof(*item));
    if (!item)
    {
        DBJ_FATAL_LOG("Out of memory: addItem");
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
static PositionedWord *collectItems(LayoutNode *run)
{
    PositionedWord *first = nullptr, **tail = &first;
    double space = 0; /* white space seen since the last item; more of it adds nothing */
    bool afterBox = false, afterMarker = false;

    for (LayoutNode *node = run->child; node; node = node->next)
    {
        switch (node->type)
        {
        case LAYOUT_TEXT:
            if (!node->tag->text.rendered)
                loadText(node->tag);
            for (Text *word = node->tag->text.rendered; word; word = word->next)
            {
                if (space == 0 && !afterMarker)
                    space = word->spaceBefore;
                if (!word->content[0])
                    continue;
                PositionedWord *item = addItem(&tail, node, word);
                item->layout.w = word->width;
                item->layout.h = word->height;
                item->spaceBefore = space;
                item->breakBefore = space > 0 || afterBox;
                space = 0;
                afterBox = afterMarker = false;
            }
            break;
        case LAYOUT_BOX:
        {
            layoutInlineBox(node);
            PositionedWord *item = addItem(&tail, node, nullptr);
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
            addItem(&tail, node, nullptr);
            space = 0;
            afterBox = false;
            break;
        case LAYOUT_MARKER: /* always first; it brings its own space */
        {
            PositionedWord *item = addItem(&tail, node, nullptr);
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

static LineNode *addLine(LayoutNode *run)
{
    LineNode *line = DBJ_CALLOC(1, sizeof(*line));
    if (!line)
    {
        DBJ_FATAL_LOG("Out of memory: addLine");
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
static double alignLine(const LayoutNode *run, LineNode *line, double top)
{
    Extent tallest = textExtent(run->parent->tag);
    for (const PositionedWord *item = line->text; item; item = item->next)
    {
        Extent extent = itemExtent(item);
        tallest.above = fmax(tallest.above, extent.above);
        tallest.below = fmax(tallest.below, extent.below);
    }

    line->baseline = top + tallest.above;
    for (PositionedWord *item = line->text; item; item = item->next)
    {
        LayoutNode *node = item->node;
        if (item->word)
            item->layout.y = round(line->baseline) - item->word->ascent;
        else if (node->type == LAYOUT_MARKER)
            item->layout.y = round(line->baseline) - markerRise * CSSPX(node->tag, fontsize) - item->layout.h;
        else if (node->type == LAYOUT_BOX)
        {
            item->layout.y = line->baseline - boxExtent(node).above + BOXPX(node, margintop);
            moveLayout(node, item->layout.x + BOXPX(node, marginleft) - node->layout.x,
                       item->layout.y - node->layout.y);
        }
    }
    return tallest.above + tallest.below;
}

double IFCLayout(LayoutNode *run, double available)
{
    double widest = 0;
    LineNode *line = nullptr;

    clearLayoutLines(run);
    for (PositionedWord *item = collectItems(run), *rest; item; item = rest)
    {
        /* From here up to the next place where the line may break. */
        PositionedWord *last = item;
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
            line = addLine(run);

        if (line->text)
        {
            line->width += item->spaceBefore;
            line->lastWord->next = item;
        }
        else
            line->text = item;
        line->lastWord = last;
        for (PositionedWord *placed = item; placed; placed = placed->next)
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
        run->layout.h += alignLine(run, line, run->layout.y + run->layout.h);
    return widest;
}
