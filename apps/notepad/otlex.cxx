// otlex.cxx - NOTEPAD.PRG's languages: Lexilla's lexers, by name
//
// This file is distributed under the GPL, version 2 or at your
// option any later version.  See doc/license.txt for details.
//
// The lexers NOTEPAD.PRG links (lexilla/lexers, Lexilla's own files, as
// they are), each made as Lexilla's catalogue would make it
// (LexerModule::Create), without the catalogue's every other lexer.

#include <cstring>
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <optional>

#include "ILexer.h"
#include "Scintilla.h"
#include "LexerModule.h"

#include "otlex.h"

using namespace Lexilla;

extern const LexerModule lmCPP;
extern const LexerModule lmMarkdown;
extern const LexerModule lmPython;
extern const LexerModule lmMake;
extern const LexerModule lmProps;
extern const LexerModule lmBash;
extern const LexerModule lmBatch;
extern const LexerModule lmDiff;
extern const LexerModule lmAs;
extern const LexerModule lmNull;

void *otlex_create(const char *name) {
	static const struct { const char *name; const LexerModule *lm; } lexers[] = {
		{"cpp", &lmCPP}, {"markdown", &lmMarkdown}, {"python", &lmPython}, {"makefile", &lmMake},
		{"props", &lmProps}, {"bash", &lmBash}, {"batch", &lmBatch}, {"diff", &lmDiff},
		{"as", &lmAs}, {"null", &lmNull},
	};
	for (const auto &l : lexers)
		if (std::strcmp(l.name, name) == 0)
			return l.lm->Create();
	return nullptr;
}
