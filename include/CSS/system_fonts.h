#ifndef SYSTEM_FONTS_H
#define SYSTEM_FONTS_H

/*
    system_fonts.h -- roadmap step 1 of
    architecture/feasible/application/fonts_solution/fonts_solution.md, step 1:
    confirm fontconfig links and that FcFontMatch() resolves the CSS generic
    keywords (sans-serif, serif, monospace) to a real file on this machine,
    logged once at startup.

    Not wired into font loading yet: FontFamily/readFontFamily() in
    CSS/parser.h and CSS/declarations.c are untouched, per the AADR's own
    "no enum change yet" for this step.
*/

void logSystemFontProbe(void);

#endif // SYSTEM_FONTS_H
