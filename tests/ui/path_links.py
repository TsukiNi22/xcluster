#!/usr/bin/env python3
# A path that exists in a line of a tool (Read(/x/y.png)) or of its result: underlined, the mouse on it previews the picture, a click opens it
# (the viewer of [ui] image_viewer, here a script writing a mark).
# Usage: tests/ui/path_links.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The paths of the transcript of the terminal: clickable, a picture previewed."""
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

T = tempfile.mkdtemp(prefix="xc-paths-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude_paths.py")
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
PICTURE = f"{T}/work/shot.png"
# a 4x4 red PNG
import zlib
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance
raw = b"".join(b"\x00" + b"\xff\x00\x00" * 4 for _ in range(4))
def chunk(kind: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
open(PICTURE, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
VIEWER = f"{T}/viewer.sh"
open(VIEWER, "w", encoding="utf-8").write(f"#!/bin/sh\necho \"$1\" > {T}/opened\n")
os.chmod(VIEWER, 0o755)
ENV["FAKE_PATH"] = PICTURE
# an answer naming files: a [label](path), a path relative to the folder of the session, the names of a table under a folder given above
os.makedirs(f"{T}/work/notes")
os.makedirs(f"{T}/work/variants")
open(f"{T}/work/notes/plan.md", "w", encoding="utf-8").write("plan\n")
open(f"{T}/work/variants/00-original.wav", "wb").write(b"RIFF")
ENV["FAKE_TEXT"] = ("See [the shot](shot.png) and notes/plan.md here. At notes/plan.md(3), then notes/plan.md:2.\n\nThe variants:\n\n```text\n" + T + "/work/variants/\n```\n\n"
                    "| File | What |\n|---|---|\n| 00-original | the base |\n| 99-missing | not there |\n")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n'
                 f'image_viewer = "{VIEWER}"\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')

def find(screen: "pyte.Screen", needle: str) -> tuple[int, int]:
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

term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():
        term.send(b"n", 1.5)
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "paths"})["data"]["id"]
    term.pump(2)
    ask({"cmd": "ui_focus", "session": sid})  # the session shown in the terminal
    term.pump(2)
    term.send(b"read it\r", 3)
    # the answer: its links (before any click: a click opens the viewer and may leave another view shown)
    for needle, what in (("(shot.png)", "a [label](path), drawn label (path)"), ("notes/plan.md", "a path relative to the folder of the session"), ("00-original", "a name under the folder above")):
        y, x = find(term.screen, needle)
        check(f"{what}: underlined", y >= 0 and term.screen.buffer[y][x + 1].underscore, term.text()[-1500:])
    # its line after it, "(3)" or ":2": in the same link, the punctuation after it left out
    y, x = find(term.screen, "plan.md(3),")
    check("a path then (line): the (line) underlined too", y >= 0 and all(term.screen.buffer[y][x + k].underscore for k in range(len("plan.md(3)"))), term.text()[-1500:])
    check("a path then (line): the comma after it plain", y >= 0 and not term.screen.buffer[y][x + len("plan.md(3)")].underscore, term.text()[-800:])
    y, x = find(term.screen, "plan.md:2.")
    check("a path then :line: the :line underlined too", y >= 0 and all(term.screen.buffer[y][x + k].underscore for k in range(len("plan.md:2"))), term.text()[-1500:])
    check("a path then :line: the dot after it plain", y >= 0 and not term.screen.buffer[y][x + len("plan.md:2")].underscore, term.text()[-800:])
    y, x = find(term.screen, "99-missing")
    check("a name that is not on the disk: plain", y >= 0 and not term.screen.buffer[y][x + 1].underscore, term.text()[-800:])
    term.send(b"\x1bl", 1.0)  # Alt+L: the links one by one
    check("Alt+L: a link lit, its target told", "link " in term.text() and "Enter open" in term.text(), term.text()[-600:])
    term.send(b"\x1b", 0.8)
    y, x = find(term.screen, "(shot.png)")
    if y >= 0:
        term.send(mouse(x + 2, y, 0) + mouse(x + 2, y, 0, True), 1.5)
        opened = open(f"{T}/opened", encoding="utf-8").read().strip() if os.path.exists(f"{T}/opened") else ""
        check("a click on [the shot](shot.png): the picture in the viewer", opened == PICTURE, opened)
    os.path.exists(f"{T}/opened") and os.remove(f"{T}/opened")
    y, x = find(term.screen, "Read(" + T[:10])
    check("the tool line is shown", y >= 0, term.text()[-1500:])
    if y >= 0:
        x += len("Read(")
        check("its path underlined", term.screen.buffer[y][x + 2].underscore, str(term.screen.buffer[y][x + 2]))
        term.send(mouse(x + 3, y), 1.5)  # the mouse on it (a move, no button)
        check("the mouse on it: its preview", "shot.png · a click: open" in term.text(), term.text()[-1500:])
        term.send(mouse(x + 3, y, 0) + mouse(x + 3, y, 0, True), 1.5)
        opened = open(f"{T}/opened", encoding="utf-8").read().strip() if os.path.exists(f"{T}/opened") else ""
        check("a click opens it in the viewer", opened == PICTURE, opened)
        ry, rx = find(term.screen, "written to " + T[:10])
        check("the path of the result underlined too", ry >= 0 and term.screen.buffer[ry][rx + len("written to ") + 2].underscore, term.text()[-800:])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
