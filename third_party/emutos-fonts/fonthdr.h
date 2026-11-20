/*
 * fonthdr.h - EmuTOS's font header, for its ST system fonts in libtos (GemX's Line-A, tos.hyp coverage)
 *
 * Copyright (C) The EmuTOS development team
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * GemX: EmuTOS's include/fonthdr.h (by way of the bare-metal edition), its types given here; the font files
 * (fnt_st_*.c, fnt_off_*.c) are EmuTOS's unchanged.  The structure is Line-A's FONT_HDR (<linea.h>).
 */
#ifndef FONTHDR_H
#define FONTHDR_H

#include <stdint.h>

typedef int16_t WORD;
typedef uint16_t UWORD;
typedef uint8_t UBYTE;

#define F_DEFAULT   1   /* this is the default font (face and size) */
#define F_HORZ_OFF  2   /* there are left and right offset tables */
#define F_STDFORM   4   /* the font is in standard (Motorola) format */
#define F_MONOSPACE 8   /* the font is monospaced */
#define F_EXT_HDR   32  /* extended header */
#define FONT_NAME_LEN 32

typedef struct font_head Fonthead;
struct font_head {
    WORD font_id;
    WORD point;
    char name[FONT_NAME_LEN];
    UWORD first_ade;
    UWORD last_ade;
    UWORD top;
    UWORD ascent;
    UWORD half;
    UWORD descent;
    UWORD bottom;
    UWORD max_char_width;
    UWORD max_cell_width;
    UWORD left_offset;
    UWORD right_offset;
    UWORD thicken;
    UWORD ul_size;
    UWORD lighten;
    UWORD skew;
    UWORD flags;
    const UBYTE *hor_table;
    const UWORD *off_table;
    const UWORD *dat_table;
    UWORD form_width;
    UWORD form_height;
    Fonthead *next_font;
    UWORD reserved;
};

extern const UWORD off_6x6_table[], off_8x8_table[];
#define off_8x16_table off_8x8_table

#endif
