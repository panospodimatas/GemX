/* OpenTOS -- the look: the appearance theme on the VDI's pens (G6c, D73).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <string.h>
#include <vdi.h>
#include "look.h"

#define WHITE   0
#define BLACK   1

static struct theme the;
static int loaded, context = LOOK_OBJECTS;

const struct theme *look(void)
{
    if (loaded)
        return &the;
    char accent[16] = "";
    const char *path = look_source(accent, sizeof(accent));
    if (!path || !path[0] || theme_load(path, &the) < 0)
        the = *theme_get();
    if (accent[0])
        theme_set_accent(&the, accent);
    if (*theme_user_file())                         /* GemBSD: the person's desktop colour over it (2026-11-11) */
        theme_person_desktop(&the, theme_user_file());
    loaded = 1;
    return &the;
}

void look_reload(void)
{
    loaded = 0;
    look();
}

/* GEM's 0-1000 for the byte c as cairo draws it -- v / 1000 a double,
 * 65535 times it a short, its high byte the pixel's: the least v whose
 * high byte is c */
static short gem_level(unsigned char c)
{
    return (short)(((long)c * 256 * 1000 + 65534) / 65535);
}

/* the pens are opaque: a translucent colour (the dock's, its frame's, a
 * shadow's) is put on them blended over the desktop's */
static unsigned char over(unsigned char c, unsigned char g, unsigned char a)
{
    return (unsigned char)((c * a + g * (255 - a) + 127) / 255);
}

void look_pens(short vh)
{
    const struct theme *t = look();
    struct theme_rgba g = t->color[TC_DESKTOP];
    for (int k = 0; k < TC_COUNT; k++) {
        struct theme_rgba c = t->color[k];
        if (c.a < 255)
            c.r = over(c.r, g.r, c.a), c.g = over(c.g, g.g, c.a), c.b = over(c.b, g.b, c.a);
        short rgb[3] = { gem_level(c.r), gem_level(c.g), gem_level(c.b) };
        vs_color(vh, LOOK_PEN(k), rgb);
    }
    if (t->metric[TM_BOX_STYLE] >= 1) {         /* TOS4's boxes: GEM's light grey (pen 8, LWHITE) is the theme's paper */
        struct theme_rgba p = t->color[TC_PAPER];
        short rgb[3] = { gem_level(p.r), gem_level(p.g), gem_level(p.b) };
        vs_color(vh, 8, rgb);
    }
    if (t->metric[TM_BOX_STYLE] == 2) {         /* the OpenTOS theme: GEM's dark grey (pen 9, LBLACK) its shade, so the 3D lines
                                                 * a library draws itself (WinDom's, FlyDials') are the theme's */
        struct theme_rgba d = t->color[TC_DARK];
        short rgb[3] = { gem_level(d.r), gem_level(d.g), gem_level(d.b) };
        vs_color(vh, 9, rgb);
    }
}

void look_context(int what)
{
    context = what;
}

int look_in(void)
{
    return context;
}

short look_pen(short gem_pen)
{
    if (gem_pen != WHITE && gem_pen != BLACK)
        return gem_pen;                     /* a program's own colour */
    int white = gem_pen == WHITE;
    switch (context) {
    case LOOK_MENU_BAR:
        return LOOK_PEN(white ? TC_BAR : TC_BAR_TEXT);
    case LOOK_MENU:
        return LOOK_PEN(white ? TC_MENU : TC_MENU_TEXT);
    default:
        return LOOK_PEN(white ? TC_PAPER : TC_INK);
    }
}

int look_metric(int m)
{
    return m >= 0 && m < TM_COUNT ? look()->metric[m] : 0;
}
