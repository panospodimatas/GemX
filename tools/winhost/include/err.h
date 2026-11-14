/* err.h - BSD err/warn for host programs on Windows (Gem-X); in winhost.c */
#ifndef GEMX_ERR_H
#define GEMX_ERR_H

#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

__attribute__((noreturn, format(printf, 2, 3))) void err(int eval, const char *fmt, ...);
__attribute__((noreturn, format(printf, 2, 3))) void errx(int eval, const char *fmt, ...);
__attribute__((format(printf, 1, 2))) void warn(const char *fmt, ...);
__attribute__((format(printf, 1, 2))) void warnx(const char *fmt, ...);
__attribute__((noreturn)) void verr(int eval, const char *fmt, va_list ap);
__attribute__((noreturn)) void verrx(int eval, const char *fmt, va_list ap);
void vwarn(const char *fmt, va_list ap);
void vwarnx(const char *fmt, va_list ap);

#ifdef __cplusplus
}
#endif

#endif
