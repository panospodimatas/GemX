/* AESXCL's additions to the AES's editor object (G_EDIT, MagiC's edit_*), A2.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GemX's G_EDIT is a text editor in an object: a buffer, a cursor, lines.  A VCL edit field (TEdit) needs one
 * line that scrolls by pixels, a selection (drawn, made with Shift and the mouse, replaced by what is typed),
 * the clipboard (the scrap), a password character, read-only text and a field's frame in the system's look.
 * These are those, as calls of the same kind (edit_x_*); a G_EDIT without a mode is GemX's as it was.
 * To go back into GemX at A7.
 */
#ifndef AESX_EDIT_H
#define AESX_EDIT_H

#include <aes.h>

#define EDIT_X_SINGLE   0x0001      /* one line: Return and Tab are not its; it scrolls sideways by pixels */
#define EDIT_X_READONLY 0x0002      /* the text is not changed by keys (the cursor moves, it can be copied) */
#define EDIT_X_FRAME    0x0004      /* a field's frame and ground, the system's (an edit field's) */
#define EDIT_X_DISABLED 0x0008      /* drawn disabled; takes nothing */

/* the mode (EDIT_X_), the password character (Unicode; 0 none), characters at most (0: the buffer's room) */
void edit_x_mode(OBJECT *tree, short obj, short mode, long passchar, long maxlen);

/* A6b: the text shown, grey, while it is empty and closed (TextHint; NULL none); one line's alignment (0 left, 1
 * centred, 2 right: Alignment) */
void edit_x_hint(OBJECT *tree, short obj, const char *hint);
void edit_x_align(OBJECT *tree, short obj, short align);

/* the selection, as byte offsets: from anchor to cursor (the cursor where the second is) */
void edit_x_select(OBJECT *tree, short obj, long anchor, long cursor);
void edit_x_get_select(OBJECT *tree, short obj, long *bsel, long *esel, long *cursor);

/* the cursor at the point (screen coordinates); extend: the selection from the anchor to it; words: a double
 * click's, the word there selected.  Drawn through whdl's rectangles (0: not drawn) */
void edit_x_point(OBJECT *tree, short obj, short whdl, short mx, short my, short extend, short words);

/* the text replaced: all of it (text NULL: the buffer's own, after the program changed it) */
void edit_x_set_text(OBJECT *tree, short obj, const char *text);

/* the selection replaced by text (typed, pasted) */
void edit_x_insert(OBJECT *tree, short obj, short whdl, const char *text);

/* the clipboard (the scrap's SCRAP.TXT): 1 done */
short edit_x_copy(OBJECT *tree, short obj);
short edit_x_cut(OBJECT *tree, short obj, short whdl);
short edit_x_paste(OBJECT *tree, short obj, short whdl);

/* how many times the text has changed (an edit field's OnChange when it moves) */
long edit_x_changes(OBJECT *tree, short obj);

#endif
