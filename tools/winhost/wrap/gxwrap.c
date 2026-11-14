/* gxwrap.c - stand-in for clang and the LLVM tools in the kernel build on Windows (Gem-X)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Kbuild names /dev/null as an input and output file all over its compiler
 * tests (cc-option, as-instr, ld-option ...).  busybox's sh maps it for
 * redirections, but a native program opening "/dev/null" finds nothing.
 * Copied as clang.exe, ld.lld.exe, llvm-ar.exe ... into host\llvmw (first on
 * PATH), this runs the real tool of the same name from REAL_DIR with every
 * "/dev/null" in an argument (alone, after '=' or ',', or glued to -o)
 * turned into NUL, and returns its exit code.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifndef REAL_DIR
#error REAL_DIR must name the real tools' folder
#endif

static wchar_t *fix(const wchar_t *a)
{
	static const wchar_t dn[] = L"/dev/null";
	size_t n = wcslen(a), k = wcslen(dn);
	wchar_t *out;

	if (n >= k && wcscmp(a + n - k, dn) == 0 &&
	    (n == k || a[n - k - 1] == L'=' || a[n - k - 1] == L',' ||
	     (n == k + 2 && a[0] == L'-' && a[1] == L'o'))) {
		out = malloc((n - k + 4) * sizeof(wchar_t));
		wmemcpy(out, a, n - k);
		wcscpy(out + n - k, L"NUL");
		return out;
	}
	return (wchar_t *)a;
}

/* append one argument, quoted by the rules CommandLineToArgvW reverses */
static wchar_t *put(wchar_t *w, const wchar_t *a)
{
	const wchar_t *p;

	if (*a && !wcspbrk(a, L" \t\n\v\"")) {
		wcscpy(w, a);
		return w + wcslen(a);
	}
	*w++ = L'"';
	for (p = a;; p++) {
		size_t bs = 0;

		while (*p == L'\\') {
			bs++;
			p++;
		}
		if (!*p) {
			while (bs--) { *w++ = L'\\'; *w++ = L'\\'; }
			break;
		}
		if (*p == L'"') {
			while (bs--) { *w++ = L'\\'; *w++ = L'\\'; }
			*w++ = L'\\';
		} else {
			while (bs--)
				*w++ = L'\\';
		}
		*w++ = *p;
	}
	*w++ = L'"';
	return w;
}

int wmain(int argc, wchar_t **argv)
{
	wchar_t self[MAX_PATH], real[MAX_PATH], *name, *line, *w;
	size_t total;
	STARTUPINFOW si;
	PROCESS_INFORMATION pi;
	DWORD code = 1;
	int i;

	GetModuleFileNameW(NULL, self, MAX_PATH);
	name = wcsrchr(self, L'\\');
	name = name ? name + 1 : self;
	_snwprintf(real, MAX_PATH, L"%ls\\%ls", REAL_DIR, name);

	total = wcslen(real) * 2 + 8;
	for (i = 1; i < argc; i++)
		total += wcslen(argv[i]) * 2 + 8;
	line = malloc(total * sizeof(wchar_t));
	w = put(line, real);
	for (i = 1; i < argc; i++) {
		*w++ = L' ';
		w = put(w, fix(argv[i]));
	}
	*w = 0;

	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	if (!CreateProcessW(real, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
		fwprintf(stderr, L"gxwrap: cannot run %ls\n", real);
		return 127;
	}
	WaitForSingleObject(pi.hProcess, INFINITE);
	GetExitCodeProcess(pi.hProcess, &code);
	CloseHandle(pi.hProcess);
	CloseHandle(pi.hThread);
	return (int)code;
}
