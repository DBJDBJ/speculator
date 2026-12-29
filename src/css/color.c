#include "css/parser.h"

#include <ctype.h>
#include <string.h>
#include <strings.h>

[[nodiscard]] static int letter_to_int_color(char value);

typedef struct
{
    const char *name;
    unsigned char r, g, b;
} named_color;

// Common CSS named colors. Not the full 147-keyword list, but enough to
// cover real-world markup that uses "red"/"blue"/... instead of hex/rgb().
static const named_color NAMED_COLORS[] = {
    {"black", 0, 0, 0}, {"silver", 192, 192, 192}, {"gray", 128, 128, 128},
    {"grey", 128, 128, 128}, {"white", 255, 255, 255}, {"maroon", 128, 0, 0},
    {"red", 255, 0, 0}, {"purple", 128, 0, 128}, {"fuchsia", 255, 0, 255},
    {"green", 0, 128, 0}, {"lime", 0, 255, 0}, {"olive", 128, 128, 0},
    {"yellow", 255, 255, 0}, {"navy", 0, 0, 128}, {"blue", 0, 0, 255},
    {"teal", 0, 128, 128}, {"aqua", 0, 255, 255}, {"cyan", 0, 255, 255},
    {"magenta", 255, 0, 255}, {"orange", 255, 165, 0}, {"pink", 255, 192, 203},
    {"brown", 165, 42, 42}, {"gold", 255, 215, 0}, {"indigo", 75, 0, 130},
    {"violet", 238, 130, 238}, {"coral", 255, 127, 80}, {"salmon", 250, 128, 114},
    {"khaki", 240, 230, 140}, {"beige", 245, 245, 220}, {"ivory", 255, 255, 240},
    {"lavender", 230, 230, 250}, {"turquoise", 64, 224, 208}, {"tan", 210, 180, 140},
    {"crimson", 220, 20, 60}, {"chocolate", 210, 105, 30}, {"orchid", 218, 112, 214},
    {"plum", 221, 160, 221}, {"skyblue", 135, 206, 235}, {"steelblue", 70, 130, 180},
    {"slategray", 112, 128, 144}, {"slategrey", 112, 128, 144},
    {"darkred", 139, 0, 0}, {"darkgreen", 0, 100, 0}, {"darkblue", 0, 0, 139},
    {"darkgray", 169, 169, 169}, {"darkgrey", 169, 169, 169},
    {"darkorange", 255, 140, 0}, {"darkviolet", 148, 0, 211},
    {"lightblue", 173, 216, 230}, {"lightgray", 211, 211, 211}, {"lightgrey", 211, 211, 211},
    {"lightgreen", 144, 238, 144}, {"lightpink", 255, 182, 193}, {"lightyellow", 255, 255, 224},
    {"lightcoral", 240, 128, 128}, {"lightcyan", 224, 255, 255},
    {"mediumblue", 0, 0, 205}, {"midnightblue", 25, 25, 112},
    {"forestgreen", 34, 139, 34}, {"seagreen", 46, 139, 87},
    {"royalblue", 65, 105, 225}, {"dodgerblue", 30, 144, 255},
    {"firebrick", 178, 34, 34}, {"hotpink", 255, 105, 180}, {"deeppink", 255, 20, 147},
    {"mediumpurple", 147, 112, 219}, {"rebeccapurple", 102, 51, 153},
};

static bool lookup_named_color(const char *str, int start, int end, int *r, int *g, int *b, int *a)
{
    constexpr int colorNameMaxLength = 32;

    int length = end - start;
    if (length <= 0 || length >= colorNameMaxLength)
        return false;

    char name[colorNameMaxLength];
    memcpy(name, str + start, (size_t)length);
    name[length] = '\0';

    if (!strcasecmp(name, "transparent"))
    {
        *r = *g = *b = 0;
        *a = 0;
        return true;
    }

    for (size_t i = 0; i < sizeof(NAMED_COLORS) / sizeof(NAMED_COLORS[0]); i++)
    {
        if (!strcasecmp(name, NAMED_COLORS[i].name))
        {
            *r = NAMED_COLORS[i].r;
            *g = NAMED_COLORS[i].g;
            *b = NAMED_COLORS[i].b;
            *a = 255;
            return true;
        }
    }

    return false;
}

void parse_rgb(char *str, int start, int end, int *r, int *g, int *b)
{
    int i = start;
    int values[10] = {0};
    int ind = -1;
    int dirty = 1; /* what comes before the first digit is not a value */
    int lastInd = i;
    while (i < end && ind < 3)
    {
        if (!isdigit(str[i]))
        {
            if (dirty == 0)
            {
                ind++;
                values[ind] = parse_int(str, lastInd, i);
            }
            lastInd = i;
            dirty = 1;
        }
        else
        {
            dirty = 0;
        }
        i++;
    }

    *r = values[0];
    *g = values[1];
    *b = values[2];

}

static void parse_hex(char *str, int start, int end, int *r, int *g, int *b, int *a)
{

    if (end - start == 3 || end - start == 4)
    {
        int red = letter_to_int_color(str[start]);
        *r = (red + 0.0) / 15 * 255;
        int green = letter_to_int_color(str[start + 1]);
        *g = (green + 0.0) / 15 * 255;

        int blue = letter_to_int_color(str[start + 2]);
        *b = (blue + 0.0) / 15 * 255;
    }

    if (end - start == 4)
    {
        int alpha = letter_to_int_color(str[start + 3]);
        *a = (alpha + 0.0) / 15 * 255;
    }

    if (end - start == 6 || end - start == 8)
    {
        int r1 = letter_to_int_color(str[start]);
        int r2 = letter_to_int_color(str[start + 1]);
        *r = r1 * 16 + r2;

        int g1 = letter_to_int_color(str[start + 2]);
        int g2 = letter_to_int_color(str[start + 3]);
        *g = g1 * 16 + g2;

        int b1 = letter_to_int_color(str[start + 4]);
        int b2 = letter_to_int_color(str[start + 5]);
        *b = b1 * 16 + b2;
    }

    if (end - start == 8)
    {
        int a1 = letter_to_int_color(str[start + 6]);
        int a2 = letter_to_int_color(str[start + 7]);
        *a = a1 * 16 + a2;
    }
}

void parse_color(char *str, int start, int end, int *r, int *g, int *b, int *a)
{
    while (start < end && str[start] != ';' && str[start] == ' ')
    {
        start++;
    }

    if (start >= end)
        return;

    if (!strncasecmp(str, "rgb(", 4))
    {
        parse_rgb(str, start + 4, end, r, g, b);
        *a = 255;
        return;
    }
    else if (!strncasecmp(str, "rgba(", 5))
    {
        parse_rgb(str, start + 4, end, r, g, b);
        return;
    }
    else if (str[start] == '#')
    {
        parse_hex(str, start + 1, end, r, g, b, a);
    }
    else
    {
        lookup_named_color(str, start, end, r, g, b, a);
    }
}

[[nodiscard]] static int letter_to_int_color(char v)
{
    v = SDL_tolower(v);
    int o = 0;
    if (v >= '0' && v <= '9')
    {
        o = (int)v - (int)'0';
    }
    else
    {
        o = (int)v - (int)'a' + 10;
    }

    return o;
}

int parse_int(char *str, int start, int end)
{
    int i = start;
    int num = 0;
    while (i < end)
    {
        if (isdigit(str[i]))
        {
            num *= 10;
            int digit = str[i] - '0';
            num += digit;
        }
        i++;
    }
    return num;
}
