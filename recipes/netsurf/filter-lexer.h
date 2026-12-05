/*
 * filter-lexer.h - in place of flex's header for libnslog's
 * src/filter.c, the bare-metal and NetBSD editions' (N8c): the lexer is
 * recipes/netsurf/nslog_filter.c.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_FILTER_LEXER_H
#define GEMX_FILTER_LEXER_H
typedef const char *YY_BUFFER_STATE;
YY_BUFFER_STATE filter__scan_string(const char *s);
void filter_push_buffer_state(YY_BUFFER_STATE b);
int filter_lex_destroy(void);
#endif
