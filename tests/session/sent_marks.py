#!/usr/bin/env python3
# A prompt sent shows its special parts a little apart in the transcript of the terminal: an @file underlined, a short paste in a shade of
# the colour of the prompt (its place kept by the session), the rest of the prompt as before.
# Usage: tests/session/sent_marks.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The marks of a prompt sent, in the terminal."""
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

T = tempfile.mkdtemp(prefix="xc-marks-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", FAKE_CLAUDE_LOG=f"{T}/fake.log", TERM="xterm-256color")
failed = False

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
    def __init__(self):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 160, 0, 0))
        self.screen = pyte.Screen(160, 50)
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

    def alive(self) -> bool:
        return os.waitpid(self.pid, os.WNOHANG) == (0, 0)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def row_of(screen: "pyte.Screen", needle: str) -> tuple[int, int]:
    # the row and the column of a text (a wide character: one cell of text and an empty one)
    for y in range(screen.lines):
        line = ""
        columns = []
        for x in range(screen.columns):
            for c in screen.buffer[y][x].data:
                line += c
                columns.append(x)
        if needle in line:
            return y, columns[line.index(needle)]
    return -1, -1

for folder in ("cfg", "data", "run", "cache", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/work/notes.txt", "w", encoding="utf-8").write("x\n")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():
        term.send(b"n", 1.5)
    ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "marks"})
    term.pump(2)
    for _ in range(3):
        if "marks" in term.text():
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    term.send(b"plain words @" + f"{T}/work/notes.txt".encode() + b" then ", 0.5)
    term.send(b"\x1b[200~PASTEDPART\x1b[201~", 0.5)
    term.send(b" end\r", 3)
    screen = term.screen
    y, x = row_of(screen, "plain words")
    check("the prompt is in the transcript", y >= 0, term.text()[-1200:])
    if y >= 0:
        plain = screen.buffer[y][x]
        fy, fx = row_of(screen, "@" + T[:8])
        at = screen.buffer[fy][fx] if fy >= 0 else plain
        py, px = row_of(screen, "PASTEDPART")
        pasted = screen.buffer[py][px] if py >= 0 else plain
        ey, ex = row_of(screen, " end")
        end = screen.buffer[ey][ex + 1] if ey >= 0 else plain
        check("its words: bold, not underlined", plain.bold and not plain.underscore, str(plain))
        check("the @file: underlined", fy >= 0 and at.underscore, str(at))
        check("the @file: a shade of the colour of the prompt", fy >= 0 and at.fg != plain.fg, f"{at.fg} / {plain.fg}")
        check("the paste: a shade of the colour of the prompt", py >= 0 and pasted.fg != plain.fg and not pasted.underscore, f"{pasted} / {plain}")
        check("after the paste: as before", ey >= 0 and end.fg == plain.fg and not end.underscore, f"{end} / {plain}")
    log = open(f"{T}/fake.log", encoding="utf-8").read()
    check("the agent gets the paste between <pasted> tags", "<pasted>PASTEDPART</pasted>" in log, log[-400:])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
