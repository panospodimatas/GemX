/*
 * NAppGUI's osgui on GEM (G13, design.md D50, D57, D64): the common
 * windows.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: oscomwin.c
 *
 * The file and folder choosers are the AES's file selector, MagiC's
 * fslx_do (lib/aes/fsel.c): the directory with its mask ("/home/name/*.PNG",
 * GEM's way), NAppGUI's file types taken by a filter of the program's
 * (fsel's mask takes one pattern only), a folder chooser's files all left
 * out.  The colour chooser is the AES's colour selector, ot_color_do (D93):
 * the screen's pens, the program's own colours, any by its red, green
 * and blue.  Both are modal, what is under them kept and given back, and
 * give their answer when they return, as GTK's and Windows' do.
 * GemX: the selector's paths are the system's (lib/aes/fsel.c, the NetBSD edition's N6f): '/' between folders, no drive
 * letters ("/home/name/" and its mask), where the bare-metal edition's were the DOS's.
 */

#include "osgui_gemx.inl"
#include "oswindow_gemx.inl"
#include "../oscomwin.h"
#include "../osgui.inl"
#include <draw2d/color.h>
#include <core/event.h>
#include <sewer/cassert.h>
#include <string.h>

/* the chosen file's or folder's path, until the next */
static char_t i_FILENAME[512];

/* the file types the selector shows (its filter's) */
static const char_t **i_FTYPES = NULL;
static uint32_t i_NFTYPES = 0;
static bool_t i_DIRMODE = FALSE;

/*---------------------------------------------------------------------------*/

/* an extension without its "*." */
static const char_t *i_ext(const char_t *ftype)
{
    if (ftype[0] == '*')
        ftype += 1;
    if (ftype[0] == '.')
        ftype += 1;
    return ftype;
}

/*---------------------------------------------------------------------------*/

static bool_t i_equ_nocase(const char_t *a, const char_t *b)
{
    for (; *a != '\0' && *b != '\0'; ++a, ++b)
    {
        char_t ca = (*a >= 'a' && *a <= 'z') ? (char_t)(*a - 32) : *a;
        char_t cb = (*b >= 'a' && *b <= 'z') ? (char_t)(*b - 32) : *b;
        if (ca != cb)
            return FALSE;
    }
    return (bool_t)(*a == '\0' && *b == '\0');
}

/*---------------------------------------------------------------------------*/

/* fslx's filter: a file shown (1) if its extension is one of the types */
static short i_filter(char *path, char *name, void *xattr)
{
    const char_t *dot = NULL;
    uint32_t i;
    unref(path);
    unref(xattr);
    if (i_DIRMODE == TRUE)
        return 0;
    if (i_NFTYPES == 0)
        return 1;
    dot = strrchr(name, '.');
    if (dot == NULL)
        return 0;
    for (i = 0; i < i_NFTYPES; ++i)
    {
        if (i_equ_nocase(dot + 1, i_ext(i_FTYPES[i])) == TRUE)
            return 1;
    }
    return 0;
}

/*---------------------------------------------------------------------------*/

/* the directory part of a path with its mask: "/home/name/" of "/home/name/*.PNG" */
static size_t i_dir_len(const char_t *path)
{
    size_t n = strlen(path);
    while (n > 0 && path[n - 1] != '/')
        n -= 1;
    return n;
}

/*---------------------------------------------------------------------------*/

static const char_t *i_oscomwin_file(const char_t *caption, const char_t **ftypes, const uint32_t size, const char_t *start_dir, const char_t *filename, const bool_t open)
{
    char path[256];
    char fname[256];
    char pattern[64];
    short button = 0, nfiles = 0, sort_mode = SORTBYNAME;
    char *pat = NULL;
    void *fsd = NULL;
    bool_t dirmode = (bool_t)(size == 1 && ftypes != NULL && strcmp(ftypes[0], "..DIR..") == 0);

    /* where it starts: start_dir, a '/' after it */
    path[0] = '\0';
    if (start_dir != NULL && start_dir[0] != '\0')
    {
        size_t n = strlen(start_dir);
        if (n > sizeof(path) - 70)
            n = sizeof(path) - 70;
        memcpy(path, start_dir, n);
        if (n > 0 && path[n - 1] != '/')
            path[n++] = '/';
        path[n] = '\0';
    }

    fname[0] = '\0';
    if (open == FALSE && filename != NULL)
    {
        strncpy(fname, filename, sizeof(fname) - 1);
        fname[sizeof(fname) - 1] = '\0';
    }

    /* one type: its mask shown; more: every file, the filter choosing */
    if (dirmode == FALSE && size == 1 && ftypes != NULL)
    {
        strcpy(pattern, "*.");
        strncat(pattern, i_ext(ftypes[0]), sizeof(pattern) - 3);
    }
    else
    {
        strcpy(pattern, "*.*");
    }

    i_FTYPES = ftypes;
    i_NFTYPES = dirmode == TRUE ? 0 : size;
    i_DIRMODE = dirmode;
    fsd = fslx_do(caption, path, (short)sizeof(path), fname, (short)sizeof(fname), pattern, i_filter, NULL, &sort_mode, 0, &button, &nfiles, &pat);
    if (fsd != NULL)
        fslx_close(fsd);
    i_FTYPES = NULL;
    i_NFTYPES = 0;
    i_DIRMODE = FALSE;

    if (fsd == NULL || button != 1)
        return NULL;

    {
        size_t d = i_dir_len(path);
        if (d >= sizeof(i_FILENAME))
            d = sizeof(i_FILENAME) - 1;
        memcpy(i_FILENAME, path, d);
        i_FILENAME[d] = '\0';
        if (dirmode == TRUE)
        {
            /* the folder: the one listed, or the one named in it */
            if (fname[0] != '\0')
            {
                size_t n = strlen(fname);
                if (fname[n - 1] == '/')
                    fname[n - 1] = '\0';
                strncat(i_FILENAME, fname, sizeof(i_FILENAME) - strlen(i_FILENAME) - 1);
            }
            else if (d > 1 && i_FILENAME[d - 1] == '/')
            {
                i_FILENAME[d - 1] = '\0';
            }
        }
        else
        {
            if (fname[0] == '\0')
                return NULL;
            strncat(i_FILENAME, fname, sizeof(i_FILENAME) - strlen(i_FILENAME) - 1);
        }
    }

    return i_FILENAME;
}

/*---------------------------------------------------------------------------*/

const char_t *oscomwin_dir(OSWindow *parent, const char_t *caption, const char_t *start_dir)
{
    const char_t *ftypes[] = {"..DIR.."};
    unref(parent);
    return i_oscomwin_file(caption, ftypes, 1, start_dir, NULL, TRUE);
}

/*---------------------------------------------------------------------------*/

const char_t *oscomwin_file(OSWindow *parent, const char_t *caption, const char_t **ftypes, const uint32_t size, const char_t *start_dir, const char_t *filename, const bool_t open)
{
    unref(parent);
    return i_oscomwin_file(caption, ftypes, size, start_dir, filename, open);
}

/*---------------------------------------------------------------------------*/

/* ---- the colour chooser: the AES's (ot_color_do) ---- */

void oscomwin_color(OSWindow *parent, const char_t *title, const real32_t x, const real32_t y, const align_t halign, const align_t valign, const color_t current, color_t *colors, const uint32_t n, Listener *OnChange)
{
    /* the AES's colour selector, every library's (ot_color_do, D93): the screen's pens, these colours, any by R, G, B */
    long extra[16];
    long rgb;
    uint8_t r, g, b;
    uint32_t k, nuser = n < 16 ? n : 16;
    uint8_t alpha = color_get_alpha(current) != 0 ? color_get_alpha(current) : 255;
    unref(parent);
    unref(x);
    unref(y);
    unref(halign);
    unref(valign);
    color_get_rgb(current, &r, &g, &b);
    rgb = (long)r << 16 | (long)g << 8 | (long)b;
    for (k = 0; k < nuser; ++k)
    {
        uint8_t ur, ug, ub;
        color_get_rgb(colors[k], &ur, &ug, &ub);
        extra[k] = (long)ur << 16 | (long)ug << 8 | (long)ub;
    }
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    if (ot_color_do(title, 0, NULL, &rgb, extra, (short)nuser, 0) && OnChange != NULL)
    {
        color_t c = color_rgba((uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb, alpha);
        wind_update(END_MCTRL);
        wind_update(END_UPDATE);
        listener_event(OnChange, ekGUI_EVENT_COLOR, NULL, &c, NULL, void, color_t, void);
    }
    else
    {
        wind_update(END_MCTRL);
        wind_update(END_UPDATE);
    }
    listener_destroy(&OnChange);
}
