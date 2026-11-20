/*
 * nslog_filter.c - libnslog's filter syntax, without flex and bison
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The bare-metal edition's, the NetBSD edition's too (N8c): its build on Windows has no flex or bison either.
 *
 * libnslog reads a filter's text ("(level:WARNING || cat:jserrors)")
 * with a flex lexer and a bison parser (src/filter-lexer.l,
 * filter-parser.y) that the bare-metal edition's build cannot make.  This is the same
 * language by recursive descent, behind the four calls src/filter.c's
 * nslog_filter_from_text makes (filter__scan_string,
 * filter_push_buffer_state, filter_parse, filter_lex_destroy), with
 * the headers it includes (filter-parser.h, filter-lexer.h, beside it):
 *
 *   filter  := '!' filter | '(' filter op filter ')' | spec
 *   op      := '&&' | '||' | '^'
 *   spec    := ('level:' | 'lvl:') LEVEL
 *            | ('cat:' | 'category:' | 'file:' | 'filename:' | 'dir:'
 *               | 'dirname:' | 'func:' | 'funcname:') pattern
 *   pattern := [^ \t:|&)^!]+
 *
 * filter_parse returns bison's codes: 0 parsed, 1 bad text, 2 no memory.
 */

#include <stdlib.h>
#include <string.h>
#include "nslog/nslog.h"
#include "filter-parser.h"
#include "filter-lexer.h"

static const char *text, *pos;

YY_BUFFER_STATE filter__scan_string(const char *s)
{
	text = pos = s;
	return (YY_BUFFER_STATE)s;
}

void filter_push_buffer_state(YY_BUFFER_STATE b)
{
	(void)b;
}

int filter_lex_destroy(void)
{
	text = pos = NULL;
	return 0;
}

static void blanks(void)
{
	while (*pos == ' ' || *pos == '\t')
		pos++;
}

static int take(const char *word)
{
	size_t n = strlen(word);

	blanks();
	if (strncmp(pos, word, n) != 0)
		return 0;
	pos += n;
	return 1;
}

static int failed;			/* 2: out of memory */

static nslog_filter_t *made(nslog_error e, nslog_filter_t *f)
{
	if (e == NSLOG_NO_MEMORY)
		failed = 2;
	return e == NSLOG_NO_ERROR ? f : NULL;
}

static nslog_filter_t *filter(void);

static nslog_filter_t *spec(void)
{
	static const struct { const char *word; nslog_level level; } levels[] = {
		{ "DEEPDEBUG", NSLOG_LEVEL_DEEPDEBUG }, { "DDEBUG", NSLOG_LEVEL_DEEPDEBUG },
		{ "DD", NSLOG_LEVEL_DEEPDEBUG }, { "DEBUG", NSLOG_LEVEL_DEBUG },
		{ "DBG", NSLOG_LEVEL_DEBUG }, { "VERBOSE", NSLOG_LEVEL_VERBOSE },
		{ "CHAT", NSLOG_LEVEL_VERBOSE }, { "INFO", NSLOG_LEVEL_INFO },
		{ "WARNING", NSLOG_LEVEL_WARNING }, { "WARN", NSLOG_LEVEL_WARNING },
		{ "ERROR", NSLOG_LEVEL_ERROR }, { "ERR", NSLOG_LEVEL_ERROR },
		{ "CRITICAL", NSLOG_LEVEL_CRITICAL }, { "CRIT", NSLOG_LEVEL_CRITICAL },
	};
	static const char *kinds[] = { "category:", "cat:", "filename:", "file:", "dirname:", "dir:",
				       "funcname:", "func:" };
	nslog_filter_t *f = NULL;
	char patt[256];
	size_t i, n;

	if (take("level:") || take("lvl:")) {
		blanks();
		for (i = 0; i < sizeof(levels) / sizeof(levels[0]); i++)
			if (take(levels[i].word))
				return made(nslog_filter_level_new(levels[i].level, &f), f);
		return NULL;
	}
	for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
		if (take(kinds[i]))
			break;
	if (i == sizeof(kinds) / sizeof(kinds[0]))
		return NULL;
	n = strcspn(pos, " \t:|&)^!");
	if (n == 0 || n >= sizeof(patt))
		return NULL;
	memcpy(patt, pos, n);
	patt[n] = 0;
	pos += n;
	switch (i / 2) {
	case 0:  return made(nslog_filter_category_new(patt, &f), f);
	case 1:  return made(nslog_filter_filename_new(patt, &f), f);
	case 2:  return made(nslog_filter_dirname_new(patt, &f), f);
	default: return made(nslog_filter_funcname_new(patt, &f), f);
	}
}

static nslog_filter_t *filter(void)
{
	nslog_filter_t *a, *b, *f = NULL;
	int op;

	if (take("!")) {
		a = filter();
		if (a == NULL)
			return NULL;
		f = made(nslog_filter_not_new(a, &f), f);
		nslog_filter_unref(a);
		return f;
	}
	if (!take("("))
		return spec();
	a = filter();
	if (a == NULL)
		return NULL;
	op = take("&&") ? 1 : take("||") ? 2 : take("^") ? 3 : 0;
	b = op ? filter() : NULL;
	if (b == NULL || !take(")")) {
		nslog_filter_unref(a);
		if (b)
			nslog_filter_unref(b);
		return NULL;
	}
	f = made(op == 1 ? nslog_filter_and_new(a, b, &f) : op == 2 ? nslog_filter_or_new(a, b, &f)
		 : nslog_filter_xor_new(a, b, &f), f);
	nslog_filter_unref(a);
	nslog_filter_unref(b);
	return f;
}

int filter_parse(nslog_filter_t **output)
{
	nslog_filter_t *f;

	failed = 0;
	f = filter();
	blanks();
	if (f != NULL && *pos != 0) {
		nslog_filter_unref(f);
		f = NULL;
	}
	if (f == NULL)
		return failed ? failed : 1;
	*output = f;
	return 0;
}
