#include "HTML/formatting.h"
#include "HTML/dom_node.h"
#include "renderer/renderer.h"

#include <dbj_defer.h>
#include <dbj_alloc.h>

#include <math.h>
#include <string.h>

static Text *parseText(char *content, TTF_Font *font, SDL_Color fg)
{
    int i = 0;
    size_t len = strlen(content);

    Text *text = nullptr;
    Text *tail = nullptr;
    int wordlen = 0;
    int maxlen = 4;
    char *currentWord = DBJ_MALLOC(maxlen);
    if (!currentWord)
        return nullptr;
    defer { DBJ_FREE(currentWord); }
    currentWord[0] = '\0';

    while (i <= len)
    {
        if (content[i] == ' ' || content[i] == '\0')
        {
            if (wordlen > 0)
            {
                currentWord[wordlen] = '\0';

                dbj_ttf_lock();
                SDL_Surface *s = TTF_RenderUTF8_Blended(font, currentWord, fg);
                dbj_ttf_unlock();
                int sOwned = 0;
                defer { if (!sOwned) SDL_FreeSurface(s); }

                Text *node = DBJ_MALLOC(sizeof(*node));
                if (!node)
                    break;
                sOwned = 1;

                node->content = SDL_strdup(currentWord);
                if (s)
                {
                    node->width = s->w;
                    node->height = s->h;
                }
                else
                {
                    node->width = 0;
                    node->height = 0;
                }

                node->s = s;
                node->t = nullptr;
                node->next = nullptr;

                if (!text)
                {
                    text = node;
                }
                else
                {
                    tail->next = node;
                }

                tail = node;
            }

            wordlen = 0;
            i++;
            continue;
        }

        if (wordlen >= maxlen - 1)
        {
            maxlen *= 2;
            char *txt = DBJ_REALLOC(currentWord, maxlen);
            if (!txt)
                break;
            currentWord = txt;
        }

        currentWord[wordlen++] = content[i];
        i++;
    }
    return text;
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
    if (font)
        TTF_SetFontHinting(font, TTF_HINTING_LIGHT); /* as Firefox: letters keep their widths */
    return font;
}

static void loadText(dom_node *tag)
{
    dbj_ttf_lock();
    TTF_Font *font = openPageFont(tag);
    dbj_ttf_unlock();

    if (!font)
        return;
    defer { dbj_ttf_lock(); TTF_CloseFont(font); dbj_ttf_unlock(); }

    /* tag->text.content may be a slice straight into the page source, or
       dom_decode()'s own owned buffer -- either way, not NUL-terminated (see
       dom_node.h). parseText() scans with strlen(), so it needs a real C string;
       this short-lived copy is released right after parseText() returns. */
    size_t len = slice_len(tag->text.content);
    char *text = DBJ_MALLOC(len + 1);
    if (!text)
        return;
    defer { DBJ_FREE(text); }
    memcpy(text, slice_ptr(tag->text.content), len);
    text[len] = '\0';

    tag->text.rendered = parseText(text, font, tag->style.color);
}

static void layoutText(dom_node *tag, LayoutNode *parent, double *w, int fitContent)
{
    if (!tag->text.rendered)
        loadText(tag);

    LineNode *line = parent->lastLine;
    Text *word = tag->text.rendered;

    if (word)
    {

        if (!line)
        {
            LineNode *l = DBJ_CALLOC(1, sizeof(*l));
            if (!l)
                return;
            parent->lines = l;
            parent->lastLine = l;
            line = l;
            line->height = word->height;
            parent->layout.h += line->height;
        }

        if (!(!fitContent && (line->width + 8.0 + word->width > parent->layout.w)) && line->height < word->height)
        {
            if (line->text)
            {
                parent->layout.h = parent->layout.h - line->height + word->height;

                PositionedWord *t = line->text;
                while (t)
                {
                    t->layout.y = parent->layout.y + parent->layout.h - t->word->height;
                    t = t->next;
                }
                line->height = word->height;
            }
        }
    }

    while (word)
    {
        Text *next = word->next;

        PositionedWord *wd = DBJ_CALLOC(1, sizeof(*wd));
        if (!wd)
            return;
        int wdOwned = 0;
        defer { if (!wdOwned) DBJ_FREE(wd); }

        wd->word = word;
        wd->layout.w = word->width;
        wd->layout.h = word->height;

        if (!fitContent && (line->width + 8.0 + word->width > parent->layout.w))
        {
            if (line->lastWord)
                line->lastWord->next = nullptr;
            LineNode *l = DBJ_CALLOC(1, sizeof(*l));
            if (!l)
                return;
            parent->lastLine = l;
            line->next = l;
            line = l;
            line->height = word->height;
            parent->layout.h += line->height;
        }
        else
        {
            if (line->lastWord)
                line->lastWord->next = wd;
        }
        wdOwned = 1;

        if (line->text)
        {
            wd->layout.x = parent->layout.x + line->width + 8;
            line->width += 8 + word->width;
            *w += word->width + 8.0;
        }
        else
        {
            wd->layout.x = parent->layout.x;
            line->width += word->width;
            *w += word->width;

            line->text = wd;
            line->lastWord = wd;
        }

        wd->layout.y = parent->layout.y + parent->layout.h - word->height;

        line->lastWord = wd;

        word = next;
    }
}

void IFCLayout(LayoutNode *root, LayoutNode *parent, double x, double y, double *w, double *h, int fitContent)
{
    if (!root)
        return;
    if (!parent)
        return;

    LayoutNode *node = root;

    while (node)
    {

        if (node->tag && node->tag->kind == DOM_TEXT)
        {

            layoutText(node->tag, parent, w, fitContent);
        }
        else
        {
            IFCLayout(node->child, parent, x, y, w, h, fitContent);
        }

        node = node->next;
    }
}
