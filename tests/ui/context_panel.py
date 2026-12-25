#!/usr/bin/env python3
# The context of a session by part in the panel of the terminal (like /context of Claude Code): the window and the auto-compact threshold
# claude told, a bar coloured by part with the free room and the room kept for the compaction, the parts with their tokens (deferred apart).
# Usage: tests/ui/context_panel.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The context of a session by part, in the panel of the terminal."""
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

T = tempfile.mkdtemp(prefix="xc-ctxpanel-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", FAKE_CLAUDE_LOG=f"{T}/fake.log", TERM="xterm-256color")
USAGE = {"categories": [{"id": "system_prompt", "name": "System prompt", "tokens": 30000, "kind": "used"},
                        {"id": "skills", "name": "Skills", "tokens": 60000, "kind": "used"},
                        {"id": "messages", "name": "Messages", "tokens": 30000, "kind": "used"},
                        {"id": "system_tools_deferred", "name": "System tools (deferred)", "tokens": 18566, "kind": "deferred"},
                        {"id": "autocompact_buffer", "name": "Autocompact buffer", "tokens": 33000, "kind": "buffer"},
                        {"id": "free_space", "name": "Free space", "tokens": 147000, "kind": "free"}],
         "totalTokens": 120000, "maxTokens": 300000, "autoCompactThreshold": 267000, "isAutoCompactEnabled": True, "messageBreakdown": {}}
ENV["FAKE_CONTEXT_USAGE"] = json.dumps(USAGE)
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
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():
        term.send(b"n", 1.5)
    ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "ctxview"})
    term.pump(2)
    for _ in range(3):
        if "ctxview" in term.text():
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    term.send(b"hello\r", 4)
    screen = term.screen
    text = term.text()
    check("the window of claude and the threshold", "/ 300k" in text and "auto-compact at" in text and "267k" in text, text[-2500:])
    y, x = row_of(screen, "Skills")
    check("a part with its tokens", y >= 0 and "60k" in "".join(screen.buffer[y][c].data for c in range(x, screen.columns)), text[-2500:])
    check("the deferred part shown apart", "System tools (deferred)" in text, text[-2500:])
    by, bx = row_of(screen, "█")
    colors = {screen.buffer[by][c].fg for c in range(bx, min(bx + 34, screen.columns)) if screen.buffer[by][c].data == "█"} if by >= 0 else set()
    check("the bar coloured by part", len(colors) >= 3, str(colors))
    room = "".join(screen.buffer[by][c].data for c in range(bx, min(bx + 34, screen.columns))) if by >= 0 else ""
    check("the free room, the room kept for the compaction", "░" in room and room.endswith("▒"), room)
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
