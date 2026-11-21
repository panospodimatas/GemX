"""gen-purec.py AES.H VDI.H OUTDIR -- the Pure C profile's <aes.h> and <vdi.h>
(the bare-metal edition's C9b6d, its design.md D30 and G10).
SPDX-License-Identifier: GPL-2.0-or-later

Pure C's GEM bindings take int where the native ones take short (a 68000's int is
16 bits; this system's is 32).  For each function of the native headers
with a short in it, the profile's header makes the name a macro for an
inline wrapper that takes and gives int: a value converted, a pointer to
one copied in and back, an array copied in and back by the length its
function gives it (VDI's pxyarray, work_out ...).  The program's own
OBJECTs, MFDBs and the rest are the native structures: a source that uses
their fields by name compiles unchanged.

C9b6g (found with BIG2): a pointer the program gives may be to one of
those structures' 16-bit fields -- wind_get(h, WF_WORKXYWH, &r.g_x,
&r.g_y, &r.g_w, &r.g_h) with a GRECT, form_center(tree, &tree->ob_x ...)
-- and an int written back there took the next field's 16 bits too.  So
each pointer goes with its type, told at compile time (__PC_PS): a short's
is given to the native call as it is, an int's copied in and back.
"""
import pathlib
import re
import sys

# arrays: (function, parameter) -> how many shorts, as a C expression of
# the other parameters; a name alone (any function) after
ARRAYS = {
    ('v_pline', 'pxy'): '2 * count', ('v_pmarker', 'pxy'): '2 * count', ('v_fillarea', 'pxy'): '2 * count',
    ('vs_clip', 'pxy'): '4', ('vr_recfl', 'pxy'): '4', ('v_bar', 'pxy'): '4', ('v_rbox', 'pxy'): '4',
    ('v_rfbox', 'pxy'): '4', ('vro_cpyfm', 'pxy'): '8', ('vrt_cpyfm', 'pxy'): '8', ('vrt_cpyfm', 'color_index'): '2',
    ('v_cellarray', 'pxy'): '4', ('vq_cellarray', 'pxy'): '4',
    ('v_cellarray', 'colarray'): 'row_length * num_rows', ('vq_cellarray', 'colarray'): 'row_len * num_rows',
    ('vs_color', 'rgb_in'): '3', ('vq_color', 'rgb'): '3', ('vsf_udpat', 'pattern'): '16 * planes',
    ('vql_attributes', 'attrib'): '6', ('vqm_attributes', 'attrib'): '5', ('vqf_attributes', 'attrib'): '5',
    ('vqt_attributes', 'attrib'): '10', ('vqt_extent', 'extent'): '8', ('vqt_fontinfo', 'distances'): '5',
    ('vqt_fontinfo', 'effects'): '3', ('v_opnwk', 'work_in'): '11', ('v_opnwk', 'work_out'): '57',
    ('v_opnvwk', 'work_in'): '11', ('v_opnvwk', 'work_out'): '57', ('vq_extnd', 'work_out'): '57',
    ('vrq_string', 'echo_xy'): '2', ('vsm_string', 'echo_xy'): '2',
    ('v_write_meta', 'intin'): 'num_intin', ('v_write_meta', 'ptsin'): '2 * num_ptsin',
    ('evnt_mesag', 'buf'): '8', ('evnt_multi', 'msg'): '8',
}
# arrays the call only reads: not copied back -- a program's work_in is
# GEM's 11 words, and writing past it overwrote what follows (D86)
INPUT_ONLY = {'work_in'}
SKIP = {'aes', 'vdi'}                       # the parameter blocks' own
TYPES = ('short', 'void', 'long', 'int', 'char', 'unsigned', 'OBJECT', 'const', 'MFDB', 'DIALOG', 'LIST_BOX',
         'FNT_DIALOG', 'void', 'GRECT', 'struct', 'XEDITINFO')


def prototypes(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    text = re.sub(r'#[^\n]*', ' ', text)
    out = []
    for m in re.finditer(r'(?:^|;|\})\s*((?:const\s+)?(?:unsigned\s+)?\w+[\s\*]+)(\w+)\s*\(([^;{}()]*(?:\([^)]*\)[^;{}()]*)*)\)\s*;',
                         text):
        ret, name, params = m.group(1).strip(), m.group(2), m.group(3).strip()
        if name in SKIP or '(' in params or ret.split()[0] in ('typedef', 'return'):
            continue
        out.append((ret, name, params))
    return out


def split_param(p):
    p = p.strip()
    m = re.match(r'^(.*?)(\w+)\s*(\[[^\]]*\])?$', p)     # (an array's size any expression: [3 * 256])
    if not m:
        return p, ''
    typ = m.group(1).strip()
    if m.group(3):
        typ += ' *'
    return re.sub(r'\s+', ' ', typ.replace('*', ' * ')).strip().replace('* *', '**'), m.group(2)


def wrapper(ret, name, params):
    ps = [] if params in ('', 'void') else [split_param(p) for p in params.split(',')]
    if not any('short' in t for t, _ in ps) and 'short' not in ret:
        return None
    sig, pre, call, post, margs = [], [], [], [], []
    for t, n in ps:
        if t in ('short', 'const short'):
            sig.append(f'int {n}')
            call.append(f'(short){n}')
            margs.append(n)
        elif t in ('short *', 'const short *'):
            # the pointer and whether it is a short's (__PC_PS): a short's as it is, an int's copied
            ln = ARRAYS.get((name, n))
            const = t.startswith('const')
            c = 'const ' if const else ''
            sig.append(f'{c}void *{n}, int {n}_s')
            margs.append(f'__PC_PS({n})')
            if ln:
                pre.append(f'short _{n}[{ln} > 0 && {ln} < 4096 ? {ln} : 1];')
                pre.append(f'for (_i = 0; !{n}_s && {n} && _i < ({ln}); _i++) _{n}[_i] = (short)((const int *){n})[_i];')
                call.append(f'{n}_s ? ({c}short *){n} : {n} ? _{n} : 0')
                if not const and n not in INPUT_ONLY:
                    post.append(f'for (_i = 0; !{n}_s && {n} && _i < ({ln}); _i++) ((int *){n})[_i] = _{n}[_i];')
            else:
                pre.append(f'short _{n} = !{n}_s && {n} ? (short)*(const int *){n} : 0;')
                call.append(f'{n}_s ? ({c}short *){n} : {n} ? &_{n} : 0')
                if not const:
                    post.append(f'if (!{n}_s && {n}) *(int *){n} = _{n};')
        else:
            sig.append(f'{t} {n}' if not t.endswith('*') else f'{t}{n}')
            call.append(n)
            margs.append(n)
    rret = 'int' if ret == 'short' else ret
    body = ['int _i;'] if any('_i' in x for x in pre + post) else []
    body += pre
    callexpr = f'{name}({", ".join(call)})'
    if rret == 'void':
        body.append(callexpr + ';')
        body += post
    else:
        body.append(f'{rret} _r = ({rret}){callexpr};')
        body += post
        body.append('return _r;')
    args = ', '.join(sig) or 'void'
    names = ', '.join(n for _, n in ps)
    return (f'static inline {rret} __pc_{name}({args})\n{{\n' + ''.join(f'    {b}\n' for b in body) + '}\n'
            f'#define {name}({names}) __pc_{name}({", ".join(margs)})\n')


# a pointer and whether it points at a short (C9b6g): __typeof__ of p + 0, so that an array is its pointer and 0
# or NULL an int's (copied, its null checked)
PC_PS = '''#ifndef __PC_PS
#define __PC_SP(p, t)   __builtin_types_compatible_p(__typeof__((p) + 0), t)
#define __PC_PS(p)      (void *)(p), (__PC_SP(p, short *) || __PC_SP(p, const short *) || \\
                                     __PC_SP(p, unsigned short *) || __PC_SP(p, const unsigned short *))
#endif

'''


# Where Pure C's own bindings differ from the native ones by more than int
# for short (D86, found with FlyDials): its AES.H's timer as two words, low
# then high (evnt_multi's 23 arguments, evnt_timer's 2); wind_set's values
# after the field as many as that field has -- a string's or a tree's
# address for WF_NAME, WF_INFO and WF_NEWDESK; and two of its names.
PUREC_AES = '''
#include <stdarg.h>

#undef evnt_multi
#define evnt_multi(flags, bclicks, bmask, bstate, m1flag, m1x, m1y, m1w, m1h, m2flag, m2x, m2y, m2w, m2h, \\
                   msg, locount, hicount, mx, my, button, kstate, key, clicks) \\
    __pc_evnt_multi(flags, bclicks, bmask, bstate, m1flag, m1x, m1y, m1w, m1h, m2flag, m2x, m2y, m2w, m2h, \\
                    __PC_PS(msg), (unsigned long)(unsigned short)(hicount) << 16 | (unsigned short)(locount), \\
                    __PC_PS(mx), __PC_PS(my), __PC_PS(button), __PC_PS(kstate), __PC_PS(key), __PC_PS(clicks))

#undef evnt_timer
static inline int __pc_evnt_timer_lohi(int locount, int hicount)
{
    return (int)evnt_timer((unsigned long)(unsigned short)hicount << 16 | (unsigned short)locount);
}
#define evnt_timer __pc_evnt_timer_lohi

#undef wind_set
static inline int __pc_wind_set_v(int handle, int field, ...)
{
    va_list ap;
    int i, r, w[4];
    va_start(ap, field);
    if (field == WF_NAME || field == WF_INFO || field == WF_NEWDESK) {
        r = wind_set_str((short)handle, (short)field, va_arg(ap, const char *));
    } else {
        for (i = 0; i < 4; i++)
            w[i] = va_arg(ap, int);
        r = wind_set((short)handle, (short)field, (short)w[0], (short)w[1], (short)w[2], (short)w[3]);
    }
    va_end(ap);
    return r;
}
#define wind_set __pc_wind_set_v

/* Pure C's _GemParBlk, for its global[]: the AES's own array (its places
 * after ap_id GemX's, four words a pointer: abi.md) */
struct __pc_gemparblk {
    short global[AES_GLOBAL];
};
#define _GemParBlk (*(struct __pc_gemparblk *)_GemParBlk_global)

#ifndef NONE
#define NONE        0x0000
#endif
#ifndef HOURGLASS
#define HOURGLASS   BUSYBEE
#endif

/* C9b6g (found with BIG2): Pure C's AES.H names the native header has not.
 * MOBLK, evnt_multi's rectangle in Pure C's ints; the keyboard's shift
 * states; MAX_LEN, a string's room. */
typedef struct {
    int m_out, m_x, m_y, m_w, m_h;
} MOBLK;
#ifndef K_RSHIFT
#define K_RSHIFT    0x0001
#define K_LSHIFT    0x0002
#define K_CTRL      0x0004
#define K_ALT       0x0008
#endif
#ifndef MAX_LEN
#define MAX_LEN     81
#endif

/* RSHDR, a resource file's header, in Pure C's ints: the file's own words
 * are 16 bits, an ST's big-endian, so a program reads them byte by byte */
typedef struct {
    int rsh_vrsn, rsh_object, rsh_tedinfo, rsh_iconblk, rsh_bitblk, rsh_frstr, rsh_string, rsh_imdata,
        rsh_frimg, rsh_trindex, rsh_nobs, rsh_ntree, rsh_nted, rsh_nib, rsh_nbb, rsh_nstring, rsh_nimages,
        rsh_rssize;
} RSHDR;

/* _app, Pure C's startup's: whether the program is an application (1) or
 * a desk accessory (0).  On GemX an accessory is a program of its own,
 * one GEM.PRG starts from C:\\SYSTEM\\ACC (D123), or the Calculator's bundle (C12): its path says which. */
#include <strings.h>
extern const char *gemsys_own_path(void);
static inline int __pc_app(void)
{
    const char *p = gemsys_own_path();
    return !(p && (strncasecmp(p, "C:\\\\SYSTEM\\\\ACC\\\\", 14) == 0
                   || strncasecmp(p, "C:\\\\SYSTEM\\\\APPS\\\\CALC.OTA\\\\", 24) == 0));
}
#define _app __pc_app()

/* vq_aes: whether the AES is there, 0, or -1 when it is not: on GemX
 * it always is */
static inline int vq_aes(void)
{
    return 0;
}
'''

PUREC_VDI = '''
/* C9b6g (found with BIG2): Pure C's VDI.H names the native header has not.
 * Its line ends; GDOS's ids and vq_vgdos, which says FONTGDOS: the VDI's
 * fonts come at any size, but there is no FSMGDOS (no FSMC cookie, no
 * v_ftext); vqt_f_extent, FSMGDOS's extent, the VDI's vqt_extent. */
#ifndef SQUARE
#define SQUARE      0
#endif
#ifndef ROUND
#define ROUND       2
#endif
#define GDOS_NONE   (-2L)
#define GDOS_FSM    0x5F46534DL
#define GDOS_FNT    0x5F464E54L
static inline unsigned long vq_vgdos(void)
{
    return GDOS_FNT;
}
/* FSMGDOS's text and sizes, for the programs that ask for them anyway:
 * v_ftext the VDI's v_gtext; vst_arbpt (any size) and vst_setsize (the
 * width's) its vst_point, which takes any size.  Functions, not macros:
 * a source may declare them itself (FlyDials' flydial.h does). */
static inline void vqt_f_extent(int handle, char *string, int *extent)
{
    vqt_extent(handle, string, extent);
}
static inline void v_ftext(int handle, int x, int y, char *string)
{
    v_gtext(handle, x, y, string);
}
static inline int vst_arbpt(int handle, int point, int *char_width, int *char_height, int *cell_width,
                            int *cell_height)
{
    return vst_point(handle, point, char_width, char_height, cell_width, cell_height);
}
static inline int vst_setsize(int handle, int point, int *char_width, int *char_height, int *cell_width,
                              int *cell_height)
{
    return vst_point(handle, point, char_width, char_height, cell_width, cell_height);
}
'''


def generate(native, out, header):
    text = pathlib.Path(native).read_text(encoding='utf-8')
    guard = f'_COMPAT_PUREC_{header.upper()}_H'
    parts = [f'/* GemX -- generated by tools/gen-purec.py from <{header}.h>: Pure C\'s int\n'
             f' * bindings over the native short ones (C9b6d; the bare-metal edition\'s D30).  Do not edit.\n'
             f' * SPDX-License-Identifier: GPL-2.0-or-later\n */\n#ifndef {guard}\n#define {guard}\n\n'
             f'#include_next <{header}.h>\n\n', PC_PS]
    n = 0
    for ret, name, params in prototypes(text):
        w = wrapper(ret, name, params)
        if w:
            parts.append(w + '\n')
            n += 1
    if header == 'aes':
        parts.append(PUREC_AES + '\n')
    if header == 'vdi':
        parts.append(PUREC_VDI + '\n')
    parts.append('#endif\n')
    pathlib.Path(out).write_text(''.join(parts), encoding='utf-8', newline='\n')
    return n


if __name__ == '__main__':
    aes, vdi, outdir = sys.argv[1:4]
    d = pathlib.Path(outdir)
    d.mkdir(parents=True, exist_ok=True)
    a = generate(aes, d / 'aes.h', 'aes')
    v = generate(vdi, d / 'vdi.h', 'vdi')
    print(f'gen-purec: {a} AES and {v} VDI functions')
