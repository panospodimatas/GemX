/* gemx_shim.c - what Hatari's DSP core takes from the rest of Hatari, for libdsp56k on Gem-X (tos.hyp
 * coverage: the Falcon's DSP for libtos's Dsp_ calls)
 *
 * This file is distributed under the GPL, version 2 or at your option any later version.
 *
 * No debugger and no disassembler here: the trace and disassembly hooks answer nothing.  Gem-X's
 * libtos (lib/tos/dsp.c) reaches the core through dsp_core_* and the two memory calls dsp_cpu.c's Gem-X
 * end adds.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "dsp_disasm.h"

FILE *TraceFile;

void Log_Printf(int level, const char *fmt, ...)
{
	(void)level, (void)fmt;
}

void DebugUI(int reason)
{
	(void)reason;
}

uint32_t SDL_GetTicks(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

void dsp56k_disasm_init(void) {}
uint16_t dsp56k_disasm(dsp_trace_disasm_t value, FILE *fp) { (void)value, (void)fp; return 1; }
const char *dsp56k_getInstructionText(void) { return ""; }
void dsp56k_disasm_reg_save(void) {}
void dsp56k_disasm_reg_compare(FILE *fp) { (void)fp; }

/* the crossbar's frame signals the DSP's serial port gives (Hatari's dsp.c): no crossbar here */
void DSP_SsiTransmit_SC1(void) {}
void DSP_SsiTransmit_SC2(uint32_t frame) { (void)frame; }
