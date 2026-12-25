#!/usr/bin/env python3
# The folded lines of the transcript in the terminal (… +7 lines (Ctrl+O to expand), ∴ Thinking (Ctrl+O to expand)) are clicked like the
# key: lit under the mouse, a click shows every part in full, a click on the thought shown folds them again.
# Usage: tests/ui/fold_click.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""A click on a folded line of the transcript unfolds it."""
import fcntl
import json
import os
import pty
import select
import signal
import socket
import struct
import sys
import tempfile
import termios
import time

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-foldclick-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", FAKE_CLAUDE_LOG=f"{T}/fake.log", TERM="xterm-256color")
failed = False
ROWS = 40

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(10)
    s.connect(f"{T}/sock")
    s.sendall((json.dumps(request) + "\n").encode())
    data = b""
    while not data.endswith(b"\n"):
        chunk = s.recv(1 << 20)
        if not chunk:
            break
        data += chunk
    s.close()
    return json.loads(data)

class Term:
    def __init__(self) -> None:
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, 160, 0, 0))
        self.screen = pyte.Screen(160, ROWS)
        self.stream = pyte.ByteStream(self.screen)

    def pump(self, sec: float) -> None:
        end = time.time() + sec
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                try:
                    self.stream.feed(os.read(self.fd, 65536))
                except OSError:
                    return

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes, wait: float = 0.5) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

for folder in ("cfg", "data", "run", "cache", "work"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')

def find(words: str) -> tuple:
    # the cell (x, y) where words start on the screen, (-1, -1): not there
    for y, line in enumerate(term.screen.display):
        if words in line:
            return line.index(words), y
    return -1, -1

def click(at: tuple) -> None:
    term.send(("\x1b[<0;%d;%dM\x1b[<0;%d;%dm" % (at[0] + 2, at[1] + 1, at[0] + 2, at[1] + 1)).encode(), 1.0)

term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "fold"})
    term.pump(2)
    for _ in range(3):
        if "fold" in term.text():
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    term.send(b"toolout", 0.5)
    term.send(b"\r", 3)
    shown = term.text()
    check("a tool result folded: its first lines, the rest told", "line3" in shown and "line4" not in shown and "+7 lines" in shown, shown[-1500:])
    at = find("… +7 lines")
    look = lambda cell: (cell.bold, cell.bg, cell.fg, cell.reverse)
    before = look(term.screen.buffer[at[1]][at[0] + 2])
    term.send(("\x1b[<35;%d;%dM" % (at[0] + 3, at[1] + 1)).encode(), 0.8)  # the mouse over it, no button
    lit = look(term.screen.buffer[at[1]][at[0] + 2])
    check("the mouse on the folded line: lit", lit != before, f"{before} -> {lit}")
    click(at)
    shown = term.text()
    check("a click on it: every part in full (the 10 lines, the thought)", "line10" in shown and "+7 lines" not in shown and "deep thought" in shown, shown[-1500:])
    click(find("∴ Thinking…"))
    shown = term.text()
    check("a click on the thought shown: folded again", "+7 lines" in shown and "line10" not in shown and "deep thought" not in shown, shown[-1500:])
    click(find("∴ Thinking ("))
    check("a click on the thought folded: shown again", "deep thought" in term.text() and "line10" in term.text(), term.text()[-1500:])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
