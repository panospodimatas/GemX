/* config.h - AbiWord 3.0.8's configuration for GemX (X11b2; the NetBSD edition's N17b2), written by hand
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What AbiWord's configure.ac defines, answered as its run with GTK 3 would (the NetBSD edition's answers for
 * NetBSD 11, its tools\libs_apps.py build_abiword, which musl gives the same; pkgsrc's options: Enchant for spelling, no default plugins, no Evolution Data Server): the
 * GTK toolkit on the unix platform, Cairo, GIO, goffice 0.10 (the system's: no goffice-bits), print, spell,
 * status bar, emacs and vi key bindings; no Redland (RDF), libical, Champlain, gcrypt (the OpenDocument
 * plugin's own SHA-1 and Blowfish, as pkgsrc's build has it), introspection or debugging.
 */
#ifndef ABI_CONFIG_H
#define ABI_CONFIG_H

#define PACKAGE "abiword"
#define PACKAGE_NAME "abiword"
#define PACKAGE_TARNAME "abiword"
#define PACKAGE_VERSION "3.0.8"
#define PACKAGE_STRING "abiword 3.0.8"
#define PACKAGE_BUGREPORT "http://www.abisource.com/"
#define PACKAGE_URL ""
#define VERSION "3.0.8"
#define ABIWORD_SERIES "3.0"

#define PLATFORM "unix"
#define TOOLKIT "gtk"
#define TOOLKIT_GTK 1
#define TOOLKIT_GTK_ALL 1
#define WITH_CAIRO 1
#define WITH_GIO 1
#define WITH_GOFFICE 1
#define HAVE_GSF_GIO 1

#define EMBEDDED_TARGET_GENERIC 1
#define EMBEDDED_TARGET_HILDON 2
#define EMBEDDED_TARGET_POKY 3

#define ENABLE_PRINT 1
#define ENABLE_SPELL 1
#define WITH_ENCHANT 1
#define ENABLE_STATUSBAR 1
#define ENABLE_EMACS_KEYBINDING 1
#define ENABLE_VI_KEYBINDING 1
#define NDEBUG 1

/* the answers to the checks configure makes (musl's, as NetBSD 11's were) */
#define STDC_HEADERS 1
#define HAVE_DLFCN_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_MEMORY_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_ALARM 1
#define HAVE_GETTIMEOFDAY 1
#define HAVE_LOCALECONV 1
#define HAVE_STRCSPN 1
#define HAVE_STRNCASECMP 1
#define HAVE_STRTOUL 1
#define LT_OBJDIR ".libs/"

/* GemX (X11b2): AbiWord 3.0.8 calls Enchant 1's names; Enchant 2 (the system's) renamed them */
#define enchant_dict_free_suggestions enchant_dict_free_string_list
#define enchant_dict_add_to_personal enchant_dict_add
#define enchant_dict_is_in_session enchant_dict_is_added

#endif /* ABI_CONFIG_H */
