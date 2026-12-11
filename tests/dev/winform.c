/* winform.c - the dev0 gate's AESXCL forms program, built on GemX for GemX and, with the windows-x64 kit, for
 * Windows (B10c): a form with a button and a timer that, at its first tick, says what it shows and ends the program.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include "aesxcl.h"

static AxControl *Form1, *Button1, *Timer1;

static void Tick(AxControl *s, void *d)
{
    (void)s, (void)d;
    printf("WINFORM: shown, form %dx%d, button \"%s\"\n", ax_client_width(Form1), ax_client_height(Form1),
           ax_caption(Button1));
    ax_terminate();
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (ax_init(argc, argv))
        return 1;
    Form1 = ax_create(AX_FORM, NULL, "Form1");
    ax_set_caption(Form1, "Built on GemX");
    ax_set_form_position(Form1, AX_POSCREENCENTER);
    ax_set_client_size(Form1, 320, 160);
    Button1 = ax_create(AX_BUTTON, Form1, "Button1");
    ax_set_bounds(Button1, 120, 60, 80, 28);
    ax_set_caption(Button1, "Hello");
    Timer1 = ax_create(AX_TIMER, Form1, "Timer1");
    ax_set_interval(Timer1, 1500);
    ax_on_timer(Timer1, Tick, NULL);
    ax_run();
    printf("WINFORM: ended\n");
    ax_done();
    return 0;
}
