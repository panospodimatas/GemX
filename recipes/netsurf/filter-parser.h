/*
 * filter-parser.h - in place of bison's header for libnslog's
 * src/filter.c, the bare-metal and NetBSD editions' (N8c): the parser is
 * recipes/netsurf/nslog_filter.c.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_FILTER_PARSER_H
#define GEMX_FILTER_PARSER_H
#include "nslog/nslog.h"
int filter_parse(nslog_filter_t **output);
#endif
