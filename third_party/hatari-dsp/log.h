/* log.h - Gem-X: Hatari's logging, none (gemx_shim.c) */
#include <stdio.h>
#define LOG_WARN 1
#define TRACE_DSP_DISASM 0
#define TRACE_DSP_DISASM_MEM 0
#define TRACE_DSP_DISASM_REG 0
#define TRACE_DSP_HOST_COMMAND 0
#define TRACE_DSP_HOST_INTERFACE 0
#define TRACE_DSP_HOST_SSI 0
#define TRACE_DSP_INTERRUPT 0
#define TRACE_DSP_STATE 0
#define LOG_TRACE(level, ...) ((void)0)
#define LOG_TRACE_LEVEL(level) 0
#define LOG_TRACE_DIRECT_INIT() ((void)0)
extern FILE *TraceFile;
void Log_Printf(int level, const char *fmt, ...);
