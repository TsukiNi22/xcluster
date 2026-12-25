#!/usr/bin/env python3
# A prompt sent stays in the transcript of the terminal as it was written: its picture [Image #1] (not its path), its long paste
# [Pasted text #1 +6 lines] (not its lines); the mouse on one previews it (the first lines of the paste, the picture), a click opens it (the
# whole paste in a popup, the picture in the viewer of [ui] image_viewer, here a script writing a mark).
# Usage: tests/session/sent_short.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The pictures and the long pastes of a prompt sent, short in the terminal."""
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
import zlib
from collections.abc import Callable

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-short-")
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
    def __init__(self) -> None:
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

    def until(self, ok: Callable[[str], bool], sec: float = 15) -> str: # the screen once it is as expected (a loaded computer draws late)
        end = time.time() + sec
        while not ok(self.text()) and time.time() < end:
            self.pump(0.2)
        return self.text()

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def find(screen: "pyte.Screen", needle: str) -> tuple[int, int]:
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

def mouse(x: int, y: int, button: int = 35, release: bool = False) -> bytes:
    return f"\x1b[<{button};{x + 1};{y + 1}{'m' if release else 'M'}".encode()

for folder in ("cfg", "data", "run", "cache", "work"):
    os.makedirs(f"{T}/{folder}")
PICTURE = f"{T}/work/shot.png"
raw = b"".join(b"\x00" + b"\xff\x00\x00" * 4 for _ in range(4))  # a 4x4 red PNG
def chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
with open(PICTURE, "wb") as out:
    out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
VIEWER = f"{T}/viewer.sh"
with open(VIEWER, "w", encoding="utf-8") as out:
    out.write(f"#!/bin/sh\necho \"$1\" > {T}/opened\n")
os.chmod(VIEWER, 0o755)
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n'
                 f'image_viewer = "{VIEWER}"\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')
PASTE = "\n".join(f"PASTE-LINE-{n}" for n in range(1, 7))
term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    session = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "short"}).get("data") or {}).get("id", "")
    term.pump(2)
    for _ in range(3):
        if "short" in term.text():
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    term.send(b"look at ", 0.4)
    term.send(b"\x1b[200~" + PASTE.encode() + b"\x1b[201~", 0.6)  # a paste of 6 lines: a block of the prompt
    term.send(b" now\r", 3)
    ask({"cmd": "send", "session": session, "text": "the picture [Image #1] here", "images": [PICTURE], "raw": True})
    term.pump(3)
    shown = term.until(lambda s: "the picture [Image #1] here" in s)
    check("the long paste: its label in the transcript", "look at [Pasted text #1 +6 lines] now" in shown, shown[-1500:])
    check("      not its lines", "PASTE-LINE-3" not in shown, shown[-1500:])
    check("the picture: [Image #1]", "the picture [Image #1] here" in shown, shown[-1500:])
    check("      not its path", "shot.png" not in shown, shown[-1500:])
    log = open(f"{T}/fake.log", encoding="utf-8").read()
    check("the agent still gets the whole paste", "PASTE-LINE-6" in log, log[-600:])
    y, x = find(term.screen, "[Pasted text #1")
    if y >= 0:
        check("the label: underlined", term.screen.buffer[y][x + 2].underscore, str(term.screen.buffer[y][x + 2]))
        term.send(mouse(x + 3, y), 1.2)  # the mouse on it (a move, no button)
        shown = term.until(lambda s: "a click: the whole text" in s)
        check("the mouse on the paste: its first lines", "PASTE-LINE-2" in shown and "a click: the whole text" in shown, shown[-1500:])
        term.send(mouse(x + 3, y, 0) + mouse(x + 3, y, 0, True), 1.2)
        shown = term.until(lambda s: "Escape / Enter: close" in s)
        check("a click: the whole paste in a popup", "PASTE-LINE-6" in shown and "Escape / Enter: close" in shown, shown[-1500:])
        term.send(b"\x1b", 0.8)
        shown = term.until(lambda s: "Escape / Enter: close" not in s)
        check("      Esc: closed", "Escape / Enter: close" not in shown, shown[-800:])
    y, x = find(term.screen, "[Image #1]")
    if y >= 0:
        term.send(mouse(x + 3, y), 1.5)
        shown = term.until(lambda s: "shot.png · a click: open" in s)
        check("the mouse on the picture: its preview", "shot.png · a click: open" in shown, shown[-1500:])
        term.send(mouse(x + 3, y, 0) + mouse(x + 3, y, 0, True), 1.5)
        term.until(lambda s: os.path.exists(f"{T}/opened"))
        opened = open(f"{T}/opened", encoding="utf-8").read().strip() if os.path.exists(f"{T}/opened") else ""
        check("a click opens it in the viewer", opened == PICTURE, opened)
    else:
        check("the picture label found", False, term.text()[-1500:])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
