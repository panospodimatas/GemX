/*
 * otlex.h - NOTEPAD.PRG's languages (otlex.cxx)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */
#ifndef OTLEX_H
#define OTLEX_H

#ifdef __cplusplus
extern "C" {
#endif

/* Lexilla's lexer of that name ("cpp", "markdown", "python", "makefile",
 * "props", "bash", "batch", "diff", "as", "null"), an ILexer5 for
 * SCI_SETILEXER; NULL for any other */
void *otlex_create(const char *name);

#ifdef __cplusplus
}
#endif

#endif
