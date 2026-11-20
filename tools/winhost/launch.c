/* launch.c - a Windows program that runs a script: GLib's tools for CMake's and meson's custom commands (the NetBSD edition's N12b; GemX X10c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Copied as NAME.exe beside NAME.cmdline, a one-line file holding the command to run (the Python
 * interpreter, -I, the script: "C:\...\python.exe" -I "C:\...\gdbus-codegen"); NAME.exe runs that command
 * with its own arguments after it, passed exactly as it was given them (the rest of its command line,
 * not split and joined again), waits, and ends with the command's exit status.  A .bat does the same
 * job worse: cmd.exe cuts %* at a newline (libsoup's mkenums_simple), and a .bat that runs another .bat
 * without "call" never comes back (WebKit's AT-SPI step runs gdbus-codegen twice).
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

int wmain(void)
{
    wchar_t exe[MAX_PATH], *cmdline = GetCommandLineW(), *rest = cmdline, *full;
    char prefix[4096];
    wchar_t wprefix[4096];
    FILE *f;
    size_t n;
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    DWORD code = 1;

    if (!GetModuleFileNameW(NULL, exe, MAX_PATH))
        return 1;
    n = wcslen(exe);
    if (n > 4 && _wcsicmp(exe + n - 4, L".exe") == 0)
        exe[n - 4] = 0;
    wcscat(exe, L".cmdline");
    f = _wfopen(exe, L"rb");
    if (!f) {
        fwprintf(stderr, L"launch: no %ls\n", exe);
        return 1;
    }
    n = fread(prefix, 1, sizeof(prefix) - 1, f);
    fclose(f);
    prefix[n] = 0;
    while (n && (prefix[n - 1] == '\n' || prefix[n - 1] == '\r'))
        prefix[--n] = 0;
    MultiByteToWideChar(CP_UTF8, 0, prefix, -1, wprefix, 4096);
    /* the arguments as given: the command line after the program's own name */
    if (*rest == L'"') {
        rest++;
        while (*rest && *rest != L'"')
            rest++;
        if (*rest)
            rest++;
    } else {
        while (*rest && *rest != L' ' && *rest != L'\t')
            rest++;
    }
    full = malloc((wcslen(wprefix) + wcslen(rest) + 2) * sizeof(wchar_t));
    if (!full)
        return 1;
    wcscpy(full, wprefix);
    wcscat(full, rest);
    if (!CreateProcessW(NULL, full, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        fwprintf(stderr, L"launch: cannot run %ls (%lu)\n", wprefix, GetLastError());
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}
