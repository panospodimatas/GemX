/*
 * filter-parser.h - in place of bison's header for libnslog's
 * src/filter.c, OpenTOS's and GemBSD's (N8c): the parser is
 * pkgsrc/netsurf/nslog_filter.c.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OPENTOS_FILTER_PARSER_H
#define OPENTOS_FILTER_PARSER_H
#include "nslog/nslog.h"
int filter_parse(nslog_filter_t **output);
#endif
