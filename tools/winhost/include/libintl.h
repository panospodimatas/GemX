/* libintl.h - no translations for host programs on Windows (Gem-X) */
#ifndef GEMX_LIBINTL_H
#define GEMX_LIBINTL_H

#define gettext(s) ((char *)(s))
#define dgettext(d, s) ((char *)(s))
#define dcgettext(d, s, c) ((char *)(s))
#define ngettext(s, p, n) ((char *)((n) == 1 ? (s) : (p)))
#define textdomain(d) ((char *)(d))
#define bindtextdomain(d, dir) ((char *)(dir))

#endif
