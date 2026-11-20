#!/usr/bin/env python3
# GemX (C9b4a) -- the bare-metal edition's tests/qmp-drive.py: drive QEMU through its QMP
# socket as a person at the machine would, keys typed on the USB keyboard
# and the USB mouse moved and clicked, each step when the log says so.
# SPDX-License-Identifier: GPL-2.0-or-later
#
# qmpdrive.py tcp:HOST:PORT LOG SCRIPT TIMEOUT
#
# The bare-metal edition's log is the serial port's: a console window's lines there as
# "termN: line", which the waits see as "line" -- its scripts, whose
# lines were the console's own, wait for them unchanged.
#
# SCRIPT, one step a line (# a comment):
#   wait REGEX      until a line of LOG after the last one waited for matches
#   type TEXT       TEXT typed as key presses; \r is Enter
#   typed TEXT      the same, each key after the program took the last
#                   (AES.SLB's AESTRACE line for it)
#   step N          each wait's own limit is N seconds from here (default 120)
#   chord K-K       the keys (QEMU's qcodes) pressed together and let go
#   click B         button B pressed, held 0.3 s, let go (a single click)
#   button B down|up, move DX DY, keydown QCODE, keyup QCODE, dump FILE
#   sleep S         S seconds (the bare-metal edition's: a window drawn before its dump)
# Each step has what is left of TIMEOUT seconds; a step that fails ends the
# script with a message on stderr.  The waits look at what the log gets
# after the driver started (on the bare-metal edition a gate's log has the boot's lines too).
import json, os, re, socket, sys, time

sock_path, log_path, script_path, timeout = sys.argv[1], sys.argv[2], sys.argv[3], float(sys.argv[4])
deadline = time.time() + timeout
KEYS = {' ': 'spc', '\r': 'ret', '\n': 'ret', '.': 'dot', ',': 'comma', '-': 'minus',
        '=': 'equal', '/': 'slash', '\\': 'backslash', ';': 'semicolon', "'": 'apostrophe',
        '[': 'bracket_left', ']': 'bracket_right', '`': 'grave_accent'}
SHIFTED = {':': 'semicolon', '_': 'minus', '+': 'equal', '?': 'slash', '|': 'backslash',
           '"': 'apostrophe', '!': '1', '@': '2', '#': '3', '$': '4', '%': '5', '^': '6',
           '&': '7', '*': '8', '(': '9', ')': '0', '<': 'comma', '>': 'dot'}
TERM = re.compile(r'^term[0-9]+: ', re.M)


def die(msg):
    sys.stderr.write("qmpdrive: %s\n" % msg)
    sys.exit(1)


def connect():
    host, port = sock_path[4:].rsplit(":", 1)
    while time.time() < deadline:
        try:
            return socket.create_connection((host, int(port)))
        except OSError:
            time.sleep(0.1)
    die("no QMP socket")


s = connect()
f = s.makefile("rw")


def reply():
    while True:
        line = f.readline()
        if not line:
            die("QMP closed")
        msg = json.loads(line)
        if "return" in msg or "error" in msg:
            return msg


def command(name, args=None):
    req = {"execute": name}
    if args is not None:
        req["arguments"] = args
    f.write(json.dumps(req) + "\n")
    f.flush()
    r = reply()
    if "error" in r:
        die("%s: %s" % (name, r["error"]))
    return r


json.loads(f.readline())                      # the greeting
command("qmp_capabilities")
STEP = int(os.environ.get("QMP_STEP", 120))


def log_text():
    try:
        text = open(log_path, "rb").read().decode("utf-8", "replace").replace("\r", "")
    except OSError:
        return ""
    return TERM.sub("", text)


# where the last wait matched: the log's start -- gem0d empties a part's log before its program starts, and that
# program may print its first question before this script is up (its length then skipped that line: "never saw",
# the gate's failures under load)
pos = 0


def wait(regex):
    global pos
    r = re.compile(regex)
    until = min(deadline, time.time() + STEP)
    while time.time() < until:
        text = log_text()
        lines = text[pos:].split("\n")
        off = pos
        for n, ln in enumerate(lines):
            last = n == len(lines) - 1
            if r.search(ln):
                pos = off + len(ln) + (0 if last else 1)
                return
            off += len(ln) + 1
        time.sleep(0.1)
    die("never saw: %s" % regex)


def key(ch):
    if ch.isalpha():
        keys = ["shift", ch.lower()] if ch.isupper() else [ch]
    elif ch.isdigit():
        keys = [ch]
    elif ch in KEYS:
        keys = [KEYS[ch]]
    elif ch in SHIFTED:
        keys = ["shift", SHIFTED[ch]]
    else:
        die("no key for %r" % ch)
    command("send-key", {"keys": [{"type": "qcode", "data": k} for k in keys], "hold-time": 40})
    time.sleep(0.12)


for raw in open(script_path, encoding="utf-8"):
    line = raw.rstrip("\n")
    if not line.strip() or line.lstrip().startswith("#"):
        continue
    verb, _, arg = line.partition(" ")
    if verb == "wait":
        wait(arg)
    elif verb == "step":
        STEP = int(arg)
    elif verb == "type":
        for ch in arg.replace("\\r", "\r"):
            key(ch)
    elif verb == "typed":
        for ch in arg.replace("\\r", "\r"):
            key(ch)
            wait(r"^AES: evnt_multi MU_KEYBD: key [0-9A-F]{2}%02X$" % ord(ch))
    elif verb == "chord":
        command("send-key", {"keys": [{"type": "qcode", "data": k} for k in arg.strip().split("-")],
                             "hold-time": 200})
        time.sleep(0.4)
    elif verb == "move":
        dx, dy = (int(v) for v in arg.split())
        command("input-send-event", {"events": [
            {"type": "rel", "data": {"axis": "x", "value": dx}},
            {"type": "rel", "data": {"axis": "y", "value": dy}}]})
        time.sleep(0.1)
    elif verb == "button":
        b, state = arg.split()
        command("input-send-event", {"events": [
            {"type": "btn", "data": {"button": b, "down": state == "down"}}]})
        time.sleep(0.1)
    elif verb == "click":
        # The NetBSD edition (N7i): the mouse nudged a pixel and back first -- a button alone after a long idle time, the
        # cursor moved by the program (appl_tplay), was now and then lost on its way from QEMU's USB mouse
        for dx in (1, -1):
            command("input-send-event", {"events": [{"type": "rel", "data": {"axis": "x", "value": dx}}]})
            time.sleep(0.15)
        for down in (True, False):
            command("input-send-event", {"events": [
                {"type": "btn", "data": {"button": arg, "down": down}}]})
            time.sleep(0.3)
    elif verb in ("keydown", "keyup"):
        command("input-send-event", {"events": [
            {"type": "key", "data": {"down": verb == "keydown",
                                       "key": {"type": "qcode", "data": arg}}}]})
        time.sleep(0.1)
    elif verb == "sleep":
        time.sleep(float(arg))
    elif verb == "dump":
        command("screendump", {"filename": arg})
    else:
        die("unknown step: %s" % line)
