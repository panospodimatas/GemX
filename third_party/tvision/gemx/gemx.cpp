/* gemx.cpp - Turbo Vision's console on Gem-X (libtvision.so.0)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * Turbo Vision (magiblot's, MIT) has a platform layer of its own: a
 * display (cells written as ANSI), an input (keys and the mouse parsed
 * out of what a terminal sends) and the event waiter.  On a Unix it takes
 * the terminal from ncurses, which needs a terminfo database -- Gem-X has
 * none (tools/pkg.py: tic is a host build).  This is OpenTOS's layer
 * (tvision/opentos/opentos.cpp, its D137) on Linux's calls, for a Gem-X
 * terminal -- the Console window (gem/console/console.c: TERM=xterm, the
 * mouse xterm's) or an SSH session's pty:
 *
 *   - the terminal raw while the program runs (termios: no echo, no
 *     line, no signals from the keys -- Ctrl+C is the program's), xterm's
 *     other screen (1049) kept for it, all given back at its end;
 *   - the screen is ANSI to handle 1 (upstream's AnsiScreenWriter), in
 *     256 colours unless COLORTERM says 24-bit or TERM a smaller screen;
 *     written as the pty takes it (poll for POLLOUT), so that none of it
 *     is lost when the other end reads slowly;
 *   - the size is the terminal's (TIOCGWINSZ), looked at again every
 *     quarter second: the Console window made bigger, an SSH client's
 *     window changed;
 *   - the keys are the terminal's bytes, as an xterm sends them -- its
 *     escape sequences, UTF-8 text -- parsed by upstream's
 *     TermIO::parseEvent; ESC and a key, Alt and it;
 *   - the mouse is xterm's: the program asks for its reports (1000, 1002,
 *     1006) and they come with the keys as SGR sequences, ESC [ < b ; x ;
 *     y M or m, which TermIO parses.
 *
 * One thread: no watcher, nothing to wake.  Upstream's signal handler
 * (sighandl.cpp: Ctrl+Z, a crash) gives the terminal back and takes it
 * again.  Upstream's platform.cpp, conctl.cpp, ncurdisp.cpp,
 * ncursinp.cpp, unixcon.cpp, linuxcon.cpp, gpminput.cpp, sigwinch.cpp,
 * errredir.cpp and unixclip.cpp are not built.
 */
#define Uses_TKeys
#define Uses_TEvent
#define Uses_TScreen
#define Uses_THardwareInfo
#include <tvision/tv.h>

#include <internal/ansiwrit.h>
#include <internal/codepage.h>
#include <internal/conctl.h>
#include <internal/getenv.h>
#include <internal/platform.h>
#include <internal/sighandl.h>
#include <internal/termio.h>
#include <internal/utf8.h>

#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <stdarg.h>
#include <stdio.h>

namespace tvision
{

// TVISION_DEBUG=1 in the environment: what the input layer saw, in /tmp/tvdbg.txt
static void dbg(const char *fmt, ...) noexcept
{
    static FILE *f;
    static int on = -1;
    if (on < 0)
        on = getenv("TVISION_DEBUG") != nullptr;
    if (!on)
        return;
    if (!f && !(f = fopen("/tmp/tvdbg.txt", "w")))
        return;
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fflush(f);
}

static long msNow() noexcept
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long) ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/////////////////////////////////////////////////////////////////////////
// ConsoleCtl: the terminal is handles 0 and 1

ConsoleCtl *ConsoleCtl::instance = nullptr;

ConsoleCtl &ConsoleCtl::getInstance() noexcept
{
    if (!instance)
        instance = new ConsoleCtl;
    return *instance;
}

void ConsoleCtl::destroyInstance() noexcept
{
    delete instance;
    instance = nullptr;
}

ConsoleCtl::ConsoleCtl() noexcept
{
    fds[0] = 0;
    fds[1] = 1;
    files[0] = stdin;
    files[1] = stdout;
}

ConsoleCtl::~ConsoleCtl()
{
}

// as the terminal takes it: a pty's buffer is the other end's to empty
void ConsoleCtl::write(const char *data, size_t bytes) const noexcept
{
    fflush(fout());
    size_t written = 0;
    int idle = 0;
    while (written < bytes)
    {
        ssize_t r = ::write(out(), data + written, bytes - written);
        if (r > 0)
        {
            written += (size_t) r;
            idle = 0;
            continue;
        }
        if (r < 0 && errno != EAGAIN && errno != EINTR)
            return;
        if (++idle > 500)                               // five seconds and it takes nothing: no one reads it
            return;
        struct pollfd p = { out(), POLLOUT, 0 };
        poll(&p, 1, 10);
    }
}

// the terminal's size, TIOCGWINSZ; else COLUMNS and LINES, else 80 by 24
TPoint ConsoleCtl::getSize() const noexcept
{
    struct winsize w;
    memset(&w, 0, sizeof(w));
    if (ioctl(out(), TIOCGWINSZ, &w) >= 0 && w.ws_col > 0 && w.ws_row > 0)
        return {w.ws_col, w.ws_row};
    int cols = getEnv<int>("COLUMNS", 0), rows = getEnv<int>("LINES", 0);
    return {cols > 0 ? cols : 80, rows > 0 ? rows : 24};
}

// upstream's: the terminal a Linux virtual console (TIOCLINUX answers) -- its character set then the VT's
bool ConsoleCtl::isLinuxConsole() const noexcept
{
    for (int fd : fds)
    {
        char subcode = 6;
        if (ioctl(fd, TIOCLINUX, &subcode) != -1)
            return true;
    }
    return false;
}

TPoint ConsoleCtl::getFontSize() const noexcept
{
    struct winsize w;                       // a terminal that says its cells' pixels; else the Console window's
    memset(&w, 0, sizeof(w));
    if (ioctl(out(), TIOCGWINSZ, &w) >= 0 && w.ws_col > 0 && w.ws_row > 0 && w.ws_xpixel > 0 && w.ws_ypixel > 0)
        return {w.ws_xpixel / w.ws_col, w.ws_ypixel / w.ws_row};
    return {8, 16};
}

/////////////////////////////////////////////////////////////////////////
// The display

class GemxDisplay final : public DisplayAdapter
{
    ConsoleCtl &con;
    AnsiScreenWriter ansiScreenWriter;

public:

    explicit GemxDisplay(ConsoleCtl &aCon) noexcept :
        con(aCon),
        ansiScreenWriter(aCon, TermCap::getDisplayCapabilities(aCon, *this))
    {
        con.write("\x1B[?1049h\x1B[0m\x1B[2J\x1B[H", 19);     // xterm's other screen, cleared
    }

    ~GemxDisplay()
    {
        ansiScreenWriter.flush();
        con.write("\x1B[0m\x1B[2J\x1B[H\x1B[?25h\x1B[?1049l", 25);
    }

    TPoint reloadScreenInfo() noexcept override
    {
        TPoint size = con.getSize();
        ansiScreenWriter.reset();
        return size;
    }

    int getColorCount() noexcept override
    {
        // the Console window draws 256 colours (24-bit ones the nearest of them), a terminal what it says
        auto colorterm = getEnv<TStringView>("COLORTERM");
        if (colorterm == "truecolor" || colorterm == "24bit")
            return 256*256*256;
        auto term = getEnv<TStringView>("TERM");
        if (term == "linux" || term == "vt100" || term == "ansi" || term == "dumb")
            return 16;
        return 256;
    }

    TPoint getFontSize() noexcept override { return con.getFontSize(); }

    void writeCell(TPoint pos, TStringView text, TColorAttr attr, bool doubleWidth) noexcept override
    {
        ansiScreenWriter.writeCell(pos, text, attr, doubleWidth);
    }

    void setCaretPosition(TPoint pos) noexcept override { ansiScreenWriter.setCaretPosition(pos); }

    void setCaretSize(int size) noexcept override
    {
        con.write(size > 0 ? "\x1B[?25h" : "\x1B[?25l", 6);
    }

    void clearScreen() noexcept override { ansiScreenWriter.clearScreen(); }
    void flush() noexcept override { ansiScreenWriter.flush(); }
};

/////////////////////////////////////////////////////////////////////////
// The input: the terminal's bytes

struct GemxGetter final : public InputGetter
{
    enum { readTimeoutMs = 50 };            // a terminal's sequence arrives whole; a person's Alt and its key close together
    int back[8];
    int nback {0};
    unsigned char buf[256];
    size_t have {0}, at {0};

    // bytes read, or the wait for some: true when there are
    bool fill(int ms) noexcept
    {
        if (at < have)
            return true;
        struct pollfd p = { 0, POLLIN, 0 };
        if (poll(&p, 1, ms) <= 0 || !(p.revents & POLLIN))
            return false;
        ssize_t r = ::read(0, buf, sizeof(buf));
        if (r <= 0)
            return false;
        have = (size_t) r, at = 0;
        return true;
    }

    // a byte of the terminal's; waits a little for one: -1 none
    int get() noexcept override
    {
        if (nback)
            return back[--nback];
        if (!fill(readTimeoutMs))
            return -1;
        int c = buf[at++];
        dbg("byte %02x\n", c);
        return c;
    }

    void unget(int k) noexcept override
    {
        if (nback < (int) (sizeof(back) / sizeof(back[0])))
            back[nback++] = k;
    }

    bool ready() noexcept
    {
        return nback || fill(0);
    }
};

static const KeyDownEvent fromAscii[32] =
{
    {{'@'},         kbLeftCtrl, {'@'}, 1},
    {{kbCtrlA},     kbLeftCtrl}, {{kbCtrlB},     kbLeftCtrl}, {{kbCtrlC},     kbLeftCtrl},
    {{kbCtrlD},     kbLeftCtrl}, {{kbCtrlE},     kbLeftCtrl}, {{kbCtrlF},     kbLeftCtrl},
    {{kbCtrlG},     kbLeftCtrl},
    {{kbBack},      0}, {{kbTab},       0}, {{kbEnter},     0},
    {{kbCtrlK},     kbLeftCtrl}, {{kbCtrlL},     kbLeftCtrl},
    {{kbEnter},     0},
    {{kbCtrlN},     kbLeftCtrl}, {{kbCtrlO},     kbLeftCtrl}, {{kbCtrlP},     kbLeftCtrl},
    {{kbCtrlQ},     kbLeftCtrl}, {{kbCtrlR},     kbLeftCtrl}, {{kbCtrlS},     kbLeftCtrl},
    {{kbCtrlT},     kbLeftCtrl}, {{kbCtrlU},     kbLeftCtrl}, {{kbCtrlV},     kbLeftCtrl},
    {{kbCtrlW},     kbLeftCtrl}, {{kbCtrlX},     kbLeftCtrl}, {{kbCtrlY},     kbLeftCtrl},
    {{kbCtrlZ},     kbLeftCtrl},
    {{kbEsc},       0},
    {{'\\'},        kbLeftCtrl, {'\\'}, 1}, {{']'},         kbLeftCtrl, {']'}, 1},
    {{'^'},         kbLeftCtrl, {'^'}, 1}, {{'_'},         kbLeftCtrl, {'_'}, 1},
};

/////////////////////////////////////////////////////////////////////////
// The input: keys, the mouse's reports, the size

class GemxInput final : public InputAdapter
{
    ConsoleCtl &con;
    InputState &state;
    GemxGetter in;
    TPoint size;
    long sizeAt {0};
    bool resized {false};
    bool raw {false};
    struct termios saved;

    enum { sizeEveryMs = 250 };

    // the terminal's size looked at again, a quarter of a second after the last time
    bool sizeChanged() noexcept
    {
        if (resized)
            return true;
        long now = msNow();
        if (now - sizeAt < sizeEveryMs)
            return false;
        sizeAt = now;
        TPoint s = con.getSize();
        if (s.x != size.x || s.y != size.y)
        {
            size = s;
            resized = true;
        }
        return resized;
    }

public:

    // Lifetimes of 'con' and 'state' exceed that of 'this'.
    GemxInput(ConsoleCtl &aCon, InputState &aState) noexcept :
        InputAdapter(0),
        con(aCon),
        state(aState)
    {
        // the terminal raw: each byte as it comes, no echo, the keys' signals and flow control the program's
        if (tcgetattr(0, &saved) == 0)
        {
            struct termios t = saved;
            t.c_iflag &= ~(tcflag_t) (IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
            t.c_lflag &= ~(tcflag_t) (ECHO | ECHONL | ICANON | ISIG | IEXTEN);
            t.c_cflag |= CS8;
            t.c_cc[VMIN] = 1;
            t.c_cc[VTIME] = 0;
            raw = tcsetattr(0, TCSAFLUSH, &t) == 0;
        }
        size = con.getSize();
        sizeAt = msNow();
        // xterm's mouse: buttons pressed and let go (1000), moved with one held (1002), as SGR (1006)
        con.write("\x1B[?1000h\x1B[?1002h\x1B[?1006h", 24);
    }

    ~GemxInput()
    {
        con.write("\x1B[?1006l\x1B[?1002l\x1B[?1000l", 24);
        if (raw)
            tcsetattr(0, TCSAFLUSH, &saved);
    }

    bool hasPendingEvents() noexcept override { return in.ready() || sizeChanged(); }

    bool getEvent(TEvent &ev) noexcept override
    {
        if (resized)
        {
            resized = false;
            ev.what = evCommand;
            ev.message.command = cmScreenChanged;
            return true;
        }
        bool r = getEvent1(ev);
        if (r)
            dbg("event what %04x key %04x mods %04x text %d mouse %d,%d b%d flags %d\n", ev.what,
                ev.keyDown.keyCode, ev.keyDown.controlKeyState, ev.keyDown.textLength, ev.mouse.where.x,
                ev.mouse.where.y, ev.mouse.buttons, ev.mouse.eventFlags);
        return r;
    }

    // xterm's SS3 keys, ESC O and a letter: F1-F4, and the arrows, Home and End in its application mode.
    // ncurses knows them from terminfo; upstream's TermIO only their modified form (ESC O 5 P)
    static bool plainSS3(GetChBuf &buf, TEvent &ev) noexcept
    {
        if (buf.get() != 0x1B || buf.get() != 'O')
            return false;
        ushort code;
        switch (buf.get())
        {
            case 'P': code = kbF1; break;
            case 'Q': code = kbF2; break;
            case 'R': code = kbF3; break;
            case 'S': code = kbF4; break;
            case 'A': code = kbUp; break;
            case 'B': code = kbDown; break;
            case 'C': code = kbRight; break;
            case 'D': code = kbLeft; break;
            case 'H': code = kbHome; break;
            case 'F': code = kbEnd; break;
            default: return false;
        }
        ev.what = evKeyDown;
        ev.keyDown = {{code}};
        return true;
    }

    bool getEvent1(TEvent &ev) noexcept
    {
        {
            GetChBuf ss3(in);
            if (plainSS3(ss3, ev))
                return true;
            ss3.reject();
        }
        GetChBuf buf(in);
        switch (TermIO::parseEvent(buf, ev, state))
        {
            case Rejected: buf.reject(); break;
            case Accepted: return true;
            case Ignored: return false;
        }

        int k = in.get();
        if (k < 0)
            return false;

        ev.what = evKeyDown;
        ev.keyDown = {};
        ev.keyDown.keyCode = kbNoKey;

        int keys[4] = {k};
        int numKeys = 1;
        bool alt = false;
        if (k == 0x1B)                              // ESC, and another: Alt and it; else the key
        {
            int k2 = in.get();
            if (k2 >= 0)
            {
                keys[0] = k2;
                alt = true;
            }
        }
        if ((uint) keys[0] < 32)
            ev.keyDown = fromAscii[keys[0]];
        else if (keys[0] == 127)
            ev.keyDown = {{kbBack}, 0};
        if (ev.keyDown.keyCode == kbNoKey)          // text: UTF-8, from the first byte's count
        {
            numKeys += Utf8BytesLeft((char) keys[0]);
            for (int i = 1; i < numKeys; ++i)
                if ((keys[i] = in.get()) == -1)
                {
                    numKeys = i;
                    break;
                }
            for (int i = 0; i < numKeys; ++i)
                ev.keyDown.text[i] = (char) keys[i];
            ev.keyDown.textLength = (uchar) numKeys;
            ev.keyDown.charScan.charCode = CpTranslator::fromUtf8({ev.keyDown.text, size_t(numKeys)});
            if (ev.keyDown.keyCode <= kbCtrlZ)
                ev.keyDown.keyCode = kbNoKey;
        }
        if (alt)
        {
            ev.keyDown.controlKeyState |= kbLeftAlt;
            TermIO::normalizeKey(ev.keyDown);
        }
        if (state.bracketedPaste)
            ev.keyDown.controlKeyState |= kbPaste;
        return ev.keyDown.keyCode != kbNoKey || ev.keyDown.textLength;
    }
};

/////////////////////////////////////////////////////////////////////////
// The console

class GemxConsoleAdapter final : public ConsoleAdapter
{
    ConsoleCtl &con;
    InputState &inputState;
    GemxInput &input;

public:

    static GemxConsoleAdapter &create(ConsoleCtl &con) noexcept
    {
        InputState &state = *new InputState;
        GemxDisplay &display = *new GemxDisplay(con);
        GemxInput &input = *new GemxInput(con, state);
        return *new GemxConsoleAdapter(con, state, display, input);
    }

    GemxConsoleAdapter(ConsoleCtl &aCon, InputState &aState, GemxDisplay &aDisplay,
                       GemxInput &aInput) noexcept :
        ConsoleAdapter(aDisplay, {&aInput}),
        con(aCon),
        inputState(aState),
        input(aInput)
    {
    }

    ~GemxConsoleAdapter()
    {
        delete &input;
        delete &display;
        delete &inputState;
    }

    // a terminal's own clipboard, by OSC 52, when the one at the other end can take it (an SSH session's)
    bool setClipboardText(TStringView text) noexcept override
    {
        return TermIO::setClipboardText(con, text, inputState);
    }

    bool requestClipboardText(void (&accept)(TStringView)) noexcept override
    {
        return TermIO::requestClipboardText(con, accept, inputState);
    }
};

/////////////////////////////////////////////////////////////////////////
// Platform's console

Platform *Platform::instance;

Platform::Platform() noexcept :
    displayBuf(getEnv<int>("TVISION_MAX_FPS", -1))
{
}

Platform &Platform::getInstance() noexcept
{
    static int init = [] ()
    {
        instance = new Platform;
        initLocale();

        (void) init;
        return 0;
    }();

    return *instance;
}

ConsoleAdapter &Platform::createConsole() noexcept
{
    return GemxConsoleAdapter::create(ConsoleCtl::getInstance());
}

void Platform::setUpConsole(ConsoleAdapter *&c) noexcept
{
    if (c == &dummyConsole)
    {
        c = &createConsole();
        SignalHandler::enable(signalCallback);
        for (auto *source : c->sources)
            if (source)
                waiter.addSource(*source);
    }
}

void Platform::restoreConsole(ConsoleAdapter *&c) noexcept
{
    if (c != &dummyConsole)
    {
        displayBuf.flushScreen(c->display);
        for (auto *source : c->sources)
            if (source)
                waiter.removeSource(*source);
        SignalHandler::disable();
        delete c;
        c = &dummyConsole;
    }
}

void Platform::checkConsole() noexcept
{
    console.lock([&] (ConsoleAdapter *&c) {
        if (!c->isAlive())
        {
            restoreConsole(c);
            setUpConsole(c);
        }
    });
}

void Platform::waitForEvents(int ms) noexcept
{
    checkConsole();

    int waitTimeoutMs = ms;
    // When the DisplayBuffer has pending changes, ensure we wake up so that they can be flushed in time.
    int flushTimeoutMs = displayBuf.timeUntilPendingFlushMs();
    if (ms < 0)
        waitTimeoutMs = flushTimeoutMs;
    else if (flushTimeoutMs >= 0)
        waitTimeoutMs = min(ms, flushTimeoutMs);

    waiter.waitForEvents(waitTimeoutMs);
}

ushort Platform::getScreenMode() noexcept
{
    return console.lock([] (ConsoleAdapter *c) {
        ushort mode;

        int colorCount = c->display.getColorCount();
        if (colorCount == 0)
            mode = TDisplay::smMono;
        else
            mode = TDisplay::smCO80;

        if (colorCount >= 256)
            mode |= TDisplay::smColor256;
        if (colorCount >= 256*256*256)
            mode |= TDisplay::smColorHigh;

        TPoint fontSize = c->display.getFontSize();
        if (fontSize.x > 0 && fontSize.y > 0 && fontSize.x >= fontSize.y)
            mode |= TDisplay::smFont8x8;

        return mode;
    });
}

void Platform::signalCallback(bool enter) noexcept
{
    if (instance && !instance->console.lockedByCurrentThread())
    {
        if (enter)
            instance->restoreConsole();
        else
            instance->setUpConsole();
    }
}

} // namespace tvision
