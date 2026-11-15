/*
 * OpenCon command history handling
 *
 * Copyright (C) 2013-2024 The EmuTOS development team
 *
 * Authors:
 *  RFB    Roger Burrows
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * OpenTOS: a line may be longer than the window is wide (MAX_LINE_SIZE):
 * it scrolls sideways, the part around the cursor shown after the prompt
 * (a long prompt shown by its end).  Each change redraws that part, the
 * cursor moving by characters of UTF-8, not bytes.  Tab completion
 * finds long names too, and quotes a name with blanks in it.
 */
#include "cmd.h"
#include "scancode.h"
#include "string.h"

/*
 *  local to this set of functions
 */
LOCAL WORD linesize;    /* the most a line holds, its NUL included */
LOCAL WORD history_num;
LOCAL char *history_line[HISTORY_SIZE];
LOCAL char *insert;     /* saves insertion point for tab completion */
LOCAL char fsfbuf[MAXPATHLEN];  /* saves Fsfirst() string for tab completion */
LOCAL char *tab_word;   /* the word being completed (after its quote) */
LOCAL WORD tab_quoted;  /* ... is in quotes */
LOCAL WORD tab_first;   /* ... is the command's name */
LOCAL char prompt[MAXPATHLEN+2];    /* as shown */
LOCAL WORD prompt_cols;
LOCAL WORD shown;       /* the line's first byte on the screen */

/*
 *  function prototypes
 */
PRIVATE WORD char_back(const char *line,WORD pos);
PRIVATE WORD char_fwd(const char *line,WORD pos,WORD len);
PRIVATE WORD columns(const char *s,const char *end);
PRIVATE void delete_bytes(char *line,WORD from,WORD to,WORD len);
PRIVATE WORD edit_line(char *line,WORD *pos,WORD *len,WORD scancode,WORD prevcode);
PRIVATE LONG getfirstnondot(const char *buffer,WORD executable_only);
PRIVATE LONG getnextfile(WORD executable_only);
PRIVATE char *insertion_point(char *start);
PRIVATE void make_prompt(void);
PRIVATE WORD next_history(char *line);
PRIVATE WORD next_word_count(const char *line,WORD pos,WORD len);
PRIVATE WORD previous_history(char *line);
PRIVATE WORD previous_word_count(const char *line,WORD pos);
PRIVATE WORD replace_line(char *line,WORD num);
PRIVATE void show(const char *line,WORD pos,WORD len);
PRIVATE char *start_of_current_word(char *line,WORD pos,WORD *quoted);

WORD read_line(char *line)
{
LONG charcode;
char c;
UWORD save_history_num;
WORD scancode, prevcode = 0;
WORD pos = 0, len = 0;

    save_history_num = history_num;     /* so that edit_line() can play with it */

    make_prompt();
    shown = 0;
    line[0] = '\0';
    show(line,pos,len);
    while(1) {
        charcode = conin();
        scancode = ((charcode >> 8) | charcode) & 0xffff;

        /* check for line-editing key & handle if so */
        prevcode = edit_line(line,&pos,&len,scancode,prevcode);
        if (prevcode >= 0) {
            show(line,pos,len);
            continue;
        }

        /* if any other non-ASCII key, ignore */
        c = LOBYTE(charcode);
        if (!c)
            continue;

        /* handle carriage return */
        if (c == '\r') {
            conout(c);
            conout('\n');       /* cr => crlf */
            line[len] = '\0';   /* nul-terminate line */
            break;
        }

        /* handle line cancel */
        if (c == CTL_C) {
            messagenl("^C");    /* tell user what happened */
            line[len] = '\0';   /* nul-terminate line */
            return -1;
        }

        /* ignore other non-printable characters */
        if ((unsigned char)c < 0x20)
            continue;

        /* if other key but line is full, ignore */
        if (len >= linesize-1)
            continue;

        /* handle a normal key: a byte of a character */
        insert_char(line,pos,len,c);
        pos++;
        len++;
        show(line,pos,len);
    }

    history_num = save_history_num;

    return 0;
}

/*
 *  insert character into the line (show() draws it)
 */
void insert_char(char *line,WORD pos,WORD len,char c)
{
char *p;

    for (p = line+len; p > line+pos; p--)
        *p = *(p-1);
    *p = c;
    line[len+1] = '\0';
}

/*
 *  initialise variables related to current screen size
 */
void init_screen(void)
{
ULONG n;

    n = getwh();                    /* get max cell number for x and y */
    screen_cols = HIWORD(n) + 1;
    screen_rows = LOWORD(n) + 1;
    linesize = MAX_LINE_SIZE;       /* wider than the screen: it scrolls */
}

/*
 *  initialise command editing globals
 */
WORD init_cmdedit(void)
{
char *p;
WORD i;

    history_num = -1;       /* means history not available */

    p = (char *)Malloc(MAX_LINE_SIZE*HISTORY_SIZE);
    if (!p)
        return -1;

    for (i = 0; i < HISTORY_SIZE; i++, p += MAX_LINE_SIZE) {
        history_line[i] = p;
        *p = '\0';
    }

    history_num = 0;

    return 0;
}

/*
 *  save a line in the history
 *  skip whitespace at start, and empty or duplicate lines
 */
void save_history(const char *line)
{
    WORD old;
    if (history_num < 0)
        return;

    while (*line == ' ')
        line++;
    if (!*line)
        return;

    old = history_num - 1;
    if (old < 0)
        old = HISTORY_SIZE - 1;
    if (strncasecmp(history_line[old],line,MAX_LINE_SIZE) == 0)
        return;

    strcpy(history_line[history_num],line);
    if (++history_num >= HISTORY_SIZE)
        history_num = 0;
}

/*
 *  the prompt: the current folder and '>', by its end if it would take
 *  more than half the width
 */
PRIVATE void make_prompt(void)
{
char path[MAXPATHLEN+2];
const char *p;
WORD most = screen_cols / 2;

    get_path(path,0);
    strcat(path,">");
    p = path;
    if (columns(path,path+strlen(path)) > most) {
        while (*p && columns(p,path+strlen(path)) > most - 3)
            p++;
        while ((*p & 0xc0) == 0x80)
            p++;
        strcpy(prompt,"...");
        strcat(prompt,p);
    } else strcpy(prompt,path);
    prompt_cols = columns(prompt,prompt+strlen(prompt));
}

/*
 *  the line on the screen, from the start of the screen's line: the
 *  prompt, then the part of the line around pos, the cursor at pos
 */
PRIVATE void show(const char *line,WORD pos,WORD len)
{
WORD width = screen_cols - 1 - prompt_cols, n, i;
const char *p;

    if (width < 8)
        width = 8;
    if (pos < shown) {          /* back into view, with some before it */
        shown = pos;
        for (i = 0; (i < width/4) && (shown > 0); i++)
            shown = char_back(line,shown);
    }
    while (columns(line+shown,line+pos) > width-1)
        shown = char_fwd(line,shown,len);

    conout('\r');
    message(prompt);
    for (p = line+shown, n = 0; p < line+len; ) {
        if ((*p & 0xc0) != 0x80) {
            if (n == width)
                break;
            n++;
        }
        conout(*p++);
    }
    escape('K');
    for (n = columns(line+pos,p); n > 0; n--)
        cursor_left();
}

/*
 *  characters (UTF-8) in s up to end
 */
PRIVATE WORD columns(const char *s,const char *end)
{
WORD n = 0;

    for ( ; s < end; s++)
        if ((*s & 0xc0) != 0x80)
            n++;
    return n;
}

PRIVATE WORD char_back(const char *line,WORD pos)
{
    do {
        pos--;
    } while ((pos > 0) && ((line[pos] & 0xc0) == 0x80));
    return pos;
}

PRIVATE WORD char_fwd(const char *line,WORD pos,WORD len)
{
    do {
        pos++;
    } while ((pos < len) && ((line[pos] & 0xc0) == 0x80));
    return pos;
}

/*
 *  top level line editing routine
 */
PRIVATE WORD edit_line(char *line,WORD *pos,WORD *len,WORD scancode,WORD prevcode)
{
char *q;
const char *name;
LONG rc;
WORD n, k, word = 0;

    switch(scancode) {
    case ARROW_UP:
        if (history_num >= 0)
            *pos = *len = previous_history(line);
        break;
    case ARROW_DOWN:
        if (history_num >= 0)
            *pos = *len = next_history(line);
        break;
    case CTRL_ARROW_LEFT:
        word = 1;
        FALLTHROUGH;
    case ARROW_LEFT:
        if (*pos > 0)
            *pos = word ? *pos - previous_word_count(line,*pos) : char_back(line,*pos);
        break;
    case CTRL_ARROW_RIGHT:
        word = 1;
        FALLTHROUGH;
    case ARROW_RIGHT:
        if (*pos < *len)
            *pos = word ? *pos + next_word_count(line,*pos,*len) : char_fwd(line,*pos,*len);
        break;
    case BACKSPACE:     /* delete char to left of cursor */
        if (*pos > 0) {
            n = char_back(line,*pos);
            delete_bytes(line,n,*pos,*len);
            *len -= *pos - n;
            *pos = n;
        }
        break;
    case DELETE:        /* delete char at cursor */
        if (*pos < *len) {
            n = char_fwd(line,*pos,*len);
            delete_bytes(line,*pos,n,*len);
            *len -= n - *pos;
        }
        break;
    case TAB:           /* tab completion */
        line[*pos] = '\0';  /* terminate line so we don't see residual data */
        *len = *pos;
        if (prevcode != TAB) {
            tab_word = start_of_current_word(line,*pos,&tab_quoted);
            tab_first = (tab_word == line) || (tab_quoted && (tab_word == line+1));
            insert = insertion_point(tab_word);     /* where we insert the names */
            n = line + *pos - tab_word;
            if (n + 2 > MAXPATHLEN)
                break;
            memcpy(fsfbuf,tab_word,n);
            fsfbuf[n] = '*';
            fsfbuf[n+1] = '\0';
            rc = getfirstnondot(fsfbuf,tab_first);
        } else {
            rc = getnextfile(tab_first);
            if (rc < 0L)    /* no more files: the first again */
                rc = getfirstnondot(fsfbuf,tab_first);
        }
        if (rc != 0L)
            break;
        name = dta->d_fname;
        k = strlen(name);
        if (!tab_quoted && strchr(name,' ')) {  /* a name with blanks: quoted */
            if (*len + 1 >= linesize)
                break;
            for (q = line + *len; q >= tab_word; q--)
                q[1] = q[0];
            *tab_word++ = DBLQUOTE;
            insert++;
            tab_quoted = 1;
        }
        if ((insert - line) + k + 2 >= linesize)
            break;
        strcpy(insert,name);
        q = insert + k;
        if (tab_quoted)
            *q++ = DBLQUOTE;
        *q = '\0';
        *pos = *len = q - line;
        break;
    default:
        return -1;      /* we didn't process this key */
    }

    return scancode;    /* we processed this key */
}

/*
 *  take bytes from..to out of the line
 */
PRIVATE void delete_bytes(char *line,WORD from,WORD to,WORD len)
{
WORD i;

    for (i = from; i + (to - from) <= len; i++)
        line[i] = line[i + (to - from)];
}

/*
 *  the next line in the circular history buffer
 */
PRIVATE WORD next_history(char *line)
{
    if (++history_num >= HISTORY_SIZE)
        history_num = 0;

    return replace_line(line,history_num);
}

/*
 *  the previous line in the circular history buffer
 */
PRIVATE WORD previous_history(char *line)
{
    if (--history_num < 0)
        history_num = HISTORY_SIZE - 1;

    return replace_line(line,history_num);
}

/*
 *  the line from the specified history buffer
 */
PRIVATE WORD replace_line(char *line,WORD num)
{
    strcpy(line,history_line[num]);

    return strlen(line);
}

/*
 *  return pointer to start of the current word: after the last blank
 *  outside quotes, and after the word's opening quote (*quoted then)
 */
PRIVATE char *start_of_current_word(char *line,WORD pos,WORD *quoted)
{
char *p, *start = line;
WORD inq = 0;

    for (p = line; p < line+pos; p++) {
        if (*p == DBLQUOTE)
            inq ^= 1;
        else if ((*p == ' ') && !inq)
            start = p + 1;
    }
    *quoted = (*start == DBLQUOTE);

    return *quoted ? start + 1 : start;
}

/*
 *  return pointer to insertion point for tab completion
 */
PRIVATE char *insertion_point(char *start)
{
char *p, *ins = NULL;

    for (p = ins = start; *p; p++) {
        if ((*p == DRIVESEP) || (*p == PATHSEP) || (*p == '\\'))     /* Gem-X: \ as / */
            ins = p+1;
    }

    return ins;
}

/*
 *  return the number of characters to the start of the
 *  next word
 */
PRIVATE WORD next_word_count(const char *line,WORD pos,WORD len)
{
const char *p;
WORD gotspace = 0;

    for (p = line+pos; p < line+len; p++) {
        if (*p == ' ')
            gotspace = 1;
        else if (gotspace)
            return p-(line+pos);
    }

    /* no spaces found, so count to end of line */
    return len-pos;
}

/*
 *  return the number of characters to the start of the
 *  previous word
 */
PRIVATE WORD previous_word_count(const char *line,WORD pos)
{
const char *p;
WORD gotword = 0;

    for (p = line+pos-1; p > line; p--) {
        if (*p != ' ')
            gotword = 1;
        else if (gotword)
            return line+pos-(p+1);
    }

    /* no spaces found, so count to start of line */
    return pos;
}

/*
 *  get first file/folder in dir that doesn't start with .
 */
PRIVATE LONG getfirstnondot(const char *buffer,WORD executable_only)
{
LONG rc;

    for (rc = Fsfirst(buffer,0x17); !rc; rc=Fsnext()) {
        if (dta->d_fname[0] == '.') /* ignore . & .. */
            continue;
        if (!executable_only)
            break;
        /* got filename, need to check for executable */
        if (program_extension(dta))
            break;
    }
    return rc;
}

/*
 *  get next file
 */
PRIVATE LONG getnextfile(WORD executable_only)
{
LONG rc;

    while(1) {
        rc = Fsnext();
        if ((rc < 0L) || !executable_only)
            break;
        /* got filename, need to check for executable */
        if (program_extension(dta))
            break;
    }

    return rc;
}
