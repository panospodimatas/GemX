/* GemX -- the touchpad's gate (gem0d part p): a touchpad made with uinput (PADHELP).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Run as root (doas) before GEM.PRG starts, so that GEM finds it: uinput's module loaded (finit_module,
 * /System/Modules, as INIT loads one), a touchpad made -- absolute X and Y, 100 by 70 mm (10 units a
 * millimetre), a finger's and two fingers' tools, a clickpad's one button -- then the program stays,
 * in a session of its own, and does what the gate writes in /run/gemx-touchpad, a line at a time:
 *   move DX DY     one finger down in the middle, moved DX, DY units in ten frames, lifted
 *   scroll DX DY   the same with two fingers
 *   click N        N fingers down, the pad pressed for 0.6 s, let go, lifted
 *   quit           the touchpad gone
 * "padhelp: ready" once it is made.
 */
#ifndef __USE_TIME_BITS64
#define __USE_TIME_BITS64
#endif
#include <errno.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#define FIFO "/run/gemx-touchpad"
#define MX 500                      /* the middle */
#define MY 350

static int ufd;

static void emit(int type, int code, int value)
{
    struct input_event e;
    memset(&e, 0, sizeof(e));
    e.type = (unsigned short)type;
    e.code = (unsigned short)code;
    e.value = value;
    if (write(ufd, &e, sizeof(e)) != (ssize_t)sizeof(e))
        perror("padhelp: write");
}

static void frame(void)
{
    emit(EV_SYN, SYN_REPORT, 0);
    usleep(15000);
}

static void fingers(int n)
{
    emit(EV_KEY, BTN_TOUCH, n > 0);
    emit(EV_KEY, BTN_TOOL_FINGER, n == 1);
    emit(EV_KEY, BTN_TOOL_DOUBLETAP, n == 2);
}

static void at(int x, int y)
{
    emit(EV_ABS, ABS_X, x);
    emit(EV_ABS, ABS_Y, y);
}

static void gesture(int n, int dx, int dy)
{
    at(MX, MY);
    fingers(n);
    frame();
    for (int k = 1; k <= 10; k++) {
        at(MX + dx * k / 10, MY + dy * k / 10);
        frame();
    }
    fingers(0);
    frame();
}

static void click(int n)
{
    at(MX, MY);
    fingers(n);
    frame();
    emit(EV_KEY, BTN_LEFT, 1);
    frame();
    usleep(600000);
    emit(EV_KEY, BTN_LEFT, 0);
    frame();
    fingers(0);
    frame();
}

static void load_uinput(void)
{
    int flags = 4, fd = open("/System/Modules/uinput.ko.zst", O_RDONLY | O_CLOEXEC);   /* MODULE_INIT_COMPRESSED_FILE */
    if (fd < 0)
        flags = 0, fd = open("/System/Modules/uinput.ko", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        if (syscall(SYS_finit_module, fd, "", flags) != 0 && errno != EEXIST)
            perror("padhelp: finit_module");
        close(fd);
    }
    for (int k = 0; k < 60 && access("/dev/uinput", F_OK); k++)
        usleep(50000);
}

static void axis(int code, int max)
{
    struct uinput_abs_setup a;
    memset(&a, 0, sizeof(a));
    a.code = (unsigned short)code;
    a.absinfo.maximum = max;
    a.absinfo.resolution = 10;
    if (ioctl(ufd, UI_ABS_SETUP, &a))
        perror("padhelp: UI_ABS_SETUP");
}

int main(void)
{
    load_uinput();
    ufd = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (ufd < 0) {
        perror("padhelp: /dev/uinput");
        return 1;
    }
    ioctl(ufd, UI_SET_EVBIT, EV_KEY);
    ioctl(ufd, UI_SET_EVBIT, EV_ABS);
    ioctl(ufd, UI_SET_EVBIT, EV_SYN);
    ioctl(ufd, UI_SET_KEYBIT, BTN_LEFT);
    ioctl(ufd, UI_SET_KEYBIT, BTN_TOUCH);
    ioctl(ufd, UI_SET_KEYBIT, BTN_TOOL_FINGER);
    ioctl(ufd, UI_SET_KEYBIT, BTN_TOOL_DOUBLETAP);
    ioctl(ufd, UI_SET_ABSBIT, ABS_X);
    ioctl(ufd, UI_SET_ABSBIT, ABS_Y);
    ioctl(ufd, UI_SET_PROPBIT, INPUT_PROP_POINTER);
    ioctl(ufd, UI_SET_PROPBIT, INPUT_PROP_BUTTONPAD);
    axis(ABS_X, 1000);
    axis(ABS_Y, 700);
    struct uinput_setup u;
    memset(&u, 0, sizeof(u));
    u.id.bustype = BUS_VIRTUAL;
    u.id.vendor = 0x4745;
    u.id.product = 0x0001;
    snprintf(u.name, sizeof(u.name), "GemX gate touchpad");
    if (ioctl(ufd, UI_DEV_SETUP, &u) || ioctl(ufd, UI_DEV_CREATE)) {
        perror("padhelp: UI_DEV_CREATE");
        return 1;
    }
    unlink(FIFO);
    if (mkfifo(FIFO, 0666) || chmod(FIFO, 0666)) {
        perror("padhelp: " FIFO);
        return 1;
    }
    printf("padhelp: ready\n");
    fflush(stdout);
    pid_t pid = fork();
    if (pid != 0)
        return pid < 0;
    setsid();                           /* out of doas's process group: its end no HUP of ours */
    int null = open("/dev/null", O_RDWR);
    dup2(null, 0), dup2(null, 1), dup2(null, 2);
    alarm(900);                         /* a gate that never said quit */
    FILE *in = fdopen(open(FIFO, O_RDWR), "r");
    char line[80];
    while (in && fgets(line, sizeof(line), in)) {
        int a = 0, b = 0;
        if (sscanf(line, "move %d %d", &a, &b) == 2)
            gesture(1, a, b);
        else if (sscanf(line, "scroll %d %d", &a, &b) == 2)
            gesture(2, a, b);
        else if (sscanf(line, "click %d", &a) == 1)
            click(a);
        else if (!strncmp(line, "quit", 4))
            break;
    }
    ioctl(ufd, UI_DEV_DESTROY);
    unlink(FIFO);
    return 0;
}
