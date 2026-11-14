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
 *
 * Built with REAL_EXE (one program) and EXTRA_ARG (an argument put first),
 * it is also host\bin\perl.exe: Git for Windows' perl with -I for the
 * modules that perl lacks (tools/winhost/perl5).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#if !defined(REAL_DIR) && !defined(REAL_EXE)
#error REAL_DIR must name the real tools' folder (or REAL_EXE one program)
#endif

/* an output file named /dev/null becomes a temporary file, removed afterwards: a linker
 * can't write NUL (lld writes a temporary file and renames it) */
static wchar_t scratch[MAX_PATH];

static const wchar_t *scratch_file(void)
{
	wchar_t dir[MAX_PATH];

	if (!scratch[0]) {
		GetTempPathW(MAX_PATH, dir);
		GetTempFileNameW(dir, L"gxw", 0, scratch);
	}
	return scratch;
}

static wchar_t *fix(const wchar_t *a, int is_output)
{
	static const wchar_t dn[] = L"/dev/null";
	size_t n = wcslen(a), k = wcslen(dn);
	wchar_t *out;

	if (is_output && wcscmp(a, dn) == 0)
		return (wchar_t *)scratch_file();
	if (wcscmp(a, L"-o/dev/null") == 0) {
		out = malloc((wcslen(scratch_file()) + 3) * sizeof(wchar_t));
		wcscpy(out, L"-o");
		wcscat(out, scratch);
		return out;
	}
	if (n >= k && wcscmp(a + n - k, dn) == 0 &&
	    (n == k || a[n - k - 1] == L'=' || a[n - k - 1] == L',')) {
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

/* A Windows link of "-o scripts/kallsyms" writes scripts/kallsyms.exe, but make (and
 * Kbuild's rules) look for scripts/kallsyms.  After such a link, scripts/kallsyms becomes a
 * hard link to the .exe.  Only for links (no -c/-S/-E) for the host (no --target). */
static void exe_alias(int argc, wchar_t **argv)
{
	const wchar_t *out = NULL, *base;
	wchar_t exe[MAX_PATH];
	int i;

	for (i = 1; i < argc; i++) {
		if (!wcscmp(argv[i], L"-c") || !wcscmp(argv[i], L"-S") || !wcscmp(argv[i], L"-E") ||
		    !wcsncmp(argv[i], L"--target", 8) || !wcscmp(argv[i], L"-target") || !wcscmp(argv[i], L"-r"))
			return;
		if (!wcscmp(argv[i], L"-o") && i + 1 < argc)
			out = argv[i + 1];
	}
	if (!out)
		return;
	base = wcsrchr(out, L'/');
	if (!base || wcsrchr(out, L'\\') > base)
		base = wcsrchr(out, L'\\');
	base = base ? base + 1 : out;
	if (wcschr(base, L'.'))
		return;
	_snwprintf(exe, MAX_PATH, L"%ls.exe", out);
	if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES)
		return;
	DeleteFileW(out);
	CreateHardLinkW(out, exe, NULL);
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
#ifdef REAL_EXE
	(void)name;
	_snwprintf(real, MAX_PATH, L"%ls", REAL_EXE);
#else
	_snwprintf(real, MAX_PATH, L"%ls\\%ls", REAL_DIR, name);
#endif

	total = wcslen(real) * 2 + 8;
#ifdef EXTRA_ARG
	total += wcslen(EXTRA_ARG) * 2 + 8;
#endif
	for (i = 1; i < argc; i++)
		total += wcslen(argv[i]) * 2 + 8;
	line = malloc(total * sizeof(wchar_t));
	w = put(line, real);
#ifdef EXTRA_ARG
	*w++ = L' ';
	w = put(w, EXTRA_ARG);
#endif
	for (i = 1; i < argc; i++) {
		*w++ = L' ';
		w = put(w, fix(argv[i], i > 1 && wcscmp(argv[i - 1], L"-o") == 0));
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
	if (scratch[0])
		DeleteFileW(scratch);
	if (code == 0)
		exe_alias(argc, argv);
	return (int)code;
}
