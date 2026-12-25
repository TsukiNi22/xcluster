#!/usr/bin/env python3
# The history of the terminal prompt (Up / Down) shows each prompt with its own pictures and pastes: the chips of the prompts browsed
# before never stay, and back on the prompt being written only its own are there.
# Usage: tests/ui/history_chips.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""Each prompt of the history with its own chips."""
from collections.abc import Callable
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

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-histchips-")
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

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def png(path: str) -> None:
    # a 4x4 red PNG
    raw = b"".join(b"\x00" + b"\xff\x00\x00" * 4 for _ in range(4))
    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))

def until(drawn: Callable[[], bool]) -> None:
    # what must appear, drawn within 10 s (a loaded computer draws late)
    end = time.time() + 10
    while not drawn() and time.time() < end:
        term.pump(0.2)

def chips() -> str:
    # the chips of the prompt: the rows of [Image #N] / [Pasted text #N] above it
    return " ".join(line for line in term.text().split("\n") if "[Image #" in line and ".png" in line)

for folder in ("cfg", "data", "run", "cache", "work"):
    os.makedirs(f"{T}/{folder}")
for name in ("alpha", "beta"):
    png(f"{T}/work/{name}.png")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')
term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    session = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "chips"}).get("data") or {}).get("id", "")
    term.pump(2)
    for _ in range(3):
        if "chips" in term.text():
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    with open(f"{T}/data/history.jsonl", "a", encoding="utf-8") as history:  # two prompts of the session, a picture each
        history.write(json.dumps({"session": session, "text": "first [Image #1]", "images": [f"{T}/work/alpha.png"]}) + "\n")
        history.write(json.dumps({"session": session, "text": "second [Image #1]", "images": [f"{T}/work/beta.png"]}) + "\n")
    term.send(b"being written", 0.5)
    check("the prompt being written: no chip", chips() == "", chips())
    term.send(b"\x1b[A", 0.8)  # Up: the newest prompt
    until(lambda: "beta.png" in chips() and "alpha.png" not in chips())
    check("Up: the newest prompt, its picture only", "beta.png" in chips() and "alpha.png" not in chips(), chips() + " | " + term.text()[-800:])
    term.send(b"\x1b[A", 0.8)  # Up: the older one
    until(lambda: "alpha.png" in chips() and "beta.png" not in chips())
    check("Up again: the older one, its picture only", "alpha.png" in chips() and "beta.png" not in chips(), chips() + " | " + term.text()[-800:])
    term.send(b"\x1b[B", 0.8)  # Down: the newest again
    until(lambda: "beta.png" in chips() and "alpha.png" not in chips())
    check("Down: the newest again, its picture only", "beta.png" in chips() and "alpha.png" not in chips(), chips())
    term.send(b"\x1b[B", 0.8)  # Down: the prompt being written
    until(lambda: chips() == "" and "being written" in term.text())
    shown = term.text()
    check("back to the prompt being written: no chip left", chips() == "" and "being written" in shown, chips() + " | " + shown[-800:])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
